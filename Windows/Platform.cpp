#include <windows.h>

#include "Platform.h"
#include "Updates.h"
#include "../Sources/Shared/update_protocol.hpp"
#include "ConfigRewrite.h"
#include "HistoryRepair.h"
#include "Diagnostics.h"
#include "OperationGuard.h"
#include "ConfigSources.h"
#include "../Sources/Shared/vendor/json.hpp"
#include <chrono>
#include <fstream>
#include <memory>
#include <shlobj.h>
#include <shobjidl.h>
#include <sstream>
#include <vector>
#include <wrl/client.h>
namespace app {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void recycleFile(const fs::path &path) {
  const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE)
    throw std::runtime_error("Cannot initialize Recycle Bin operation");
  struct Apartment {
    bool owned;
    ~Apartment() { if (owned) CoUninitialize(); }
  } apartment{SUCCEEDED(initialized)};
  Microsoft::WRL::ComPtr<IFileOperation> operation;
  Microsoft::WRL::ComPtr<IShellItem> item;
  HRESULT result = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&operation));
  if (SUCCEEDED(result)) result = operation->SetOperationFlags(FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | FOFX_RECYCLEONDELETE | FOFX_EARLYFAILURE);
  if (SUCCEEDED(result)) result = SHCreateItemFromParsingName(fs::absolute(path).c_str(), nullptr, IID_PPV_ARGS(&item));
  if (SUCCEEDED(result)) result = operation->DeleteItem(item.Get(), nullptr);
  if (SUCCEEDED(result)) result = operation->PerformOperations();
  BOOL aborted = FALSE;
  if (SUCCEEDED(result)) result = operation->GetAnyOperationsAborted(&aborted);
  if (FAILED(result) || aborted || fs::exists(path))
    throw std::runtime_error("Cannot move login file to Recycle Bin (HRESULT " + std::to_string(static_cast<unsigned long>(result)) + ")");
}
std::string utf8(const std::wstring &s) {
  if (s.empty())
    return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0,
                              nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n,
                      nullptr, nullptr);
  return out;
}
std::wstring wide(const std::string &s) {
  if (s.empty())
    return {};
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(),
                              int(s.size()), nullptr, 0);
  if (!n)
    throw std::runtime_error("Invalid UTF-8");
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}
void ensure(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}
std::string read(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  ensure(bool(in), "Cannot read configuration");
  std::ostringstream out;
  out << in.rdbuf();
  ensure(!in.bad(), "Configuration read failed");
  return out.str();
}
void regular(const fs::path &p) {
  if (!fs::exists(p))
    return;
  DWORD flags = GetFileAttributesW(p.c_str());
  ensure(fs::is_regular_file(p) && !(flags & FILE_ATTRIBUTE_REPARSE_POINT),
         "Expected a regular file, not a link");
}
std::string windowsFailure(const char *action, DWORD code) {
  LPWSTR detail = nullptr;
  FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                     FORMAT_MESSAGE_IGNORE_INSERTS,
                 nullptr, code, 0, reinterpret_cast<LPWSTR>(&detail), 0, nullptr);
  std::string result = std::string(action) + "（Windows 错误码 " + std::to_string(code) + "）";
  if (detail) { result += "：" + utf8(detail); LocalFree(detail); }
  return result;
}
void atomic(const fs::path &p, const std::string &data, bool replace = true) {
  regular(p);
  fs::create_directories(p.parent_path());
  auto tmp = p;
  tmp +=
      L".write-" +
      std::to_wstring(
          std::chrono::high_resolution_clock::now().time_since_epoch().count());
  HANDLE file =
      CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    throw std::runtime_error(windowsFailure("无法创建临时配置文件", GetLastError()));
  DWORD written = 0;
  bool ok =
      data.size() <= MAXDWORD &&
      WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) &&
      written == data.size() && FlushFileBuffers(file);
  DWORD failureCode = ok ? ERROR_SUCCESS : GetLastError();
  CloseHandle(file);
  if (ok && !MoveFileExW(tmp.c_str(), p.c_str(),
                         (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH)) {
    failureCode = GetLastError();
    ok = false;
  }
  if (!ok) {
    std::error_code ignored;
    fs::remove(tmp, ignored);
    throw std::runtime_error(windowsFailure("无法写入连接配置", failureCode));
  }
}
using Buffer = std::unique_ptr<char, decltype(&yilai_config_free)>;
std::string desktopMode(const fs::path &root) {
  try {
    const auto state = root / L".codex-global-state.json";
    regular(state);
    if (!fs::exists(state) || fs::file_size(state) > 16ULL * 1024 * 1024)
      return {};
    auto value = Json::parse(read(state), nullptr, false);
    if (value.is_discarded() || !value.is_object())
      return {};
    const auto atom = value.find("electron-persisted-atom-state");
    if (atom == value.end() || !atom->is_object())
      return {};
    const auto modes = atom->find("agent-mode-by-host-id");
    if (modes == atom->end() || !modes->is_object())
      return {};
    const auto mode = modes->find("local");
    return mode != modes->end() && mode->is_string()
               ? mode->get<std::string>()
               : std::string();
  } catch (...) {
    return {};
  }
}
std::string preserveDesktopMode(const fs::path &root,
                                const std::string &config) {
  const auto mode = desktopMode(root);
  if (mode.empty())
    return config;
  char *error = nullptr;
  Buffer output(yilai_apply_desktop_mode(config.c_str(), mode.c_str(), &error),
                yilai_config_free);
  Buffer detail(error, yilai_config_free);
  ensure(output != nullptr,
         detail ? detail.get() : "无法保留 Codex 默认权限设置");
  return output.get();
}
struct OperationLog {
  YilaiDiagnostic *context;
  std::string stage = "start";
  std::string label = "开始操作";
  std::function<void(const std::wstring &)> progress;
  void step(const char *code, const char *description) {
    stage = code;
    label = description;
    yilai_diagnostic_event(context, code, description);
    if (progress) progress(wide(description));
  }
};
} // namespace
fs::path home() {
  wchar_t *env = nullptr;
  size_t n = 0;
  if (_wdupenv_s(&env, &n, L"CODEX_HOME") == 0 && env) {
    std::wstring value(env);
    free(env);
    if (!value.empty())
      return fs::absolute(value).lexically_normal();
  }
  PWSTR profile = nullptr;
  ensure(
      SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &profile)),
      "Cannot locate home directory");
  fs::path root(profile);
  CoTaskMemFree(profile);
  return root / L".codex";
}
std::wstring mode(const fs::path &root) {
  auto file = root / L"config.toml";
  if (!fs::exists(file))
    return L"尚未配置";
  switch (yilai_config_mode(read(file).c_str())) {
  case 0:
    return L"OpenAI 官方";
  case 1:
    return L"易来 API";
  case 2:
    return L"其他 CCS / 第三方连接";
  default:
    return L"配置需要检查";
  }
}
static RunResult writeModelCatalog(const fs::path &root, const std::string &data) {
  const auto path = root / L"yilai-model-catalog.json";
  regular(path);
  const bool existed = fs::exists(path);
  const auto before = existed ? read(path) : std::string();
  std::string active;
  const auto incoming = updates::catalog(data, &active);
  updates::additive(updates::catalog(yilai_model_catalog()), incoming);
  if (existed) updates::additive(updates::catalog(before), incoming);
  const auto config = root / L"config.toml";
  regular(config);
  const auto configBefore = fs::exists(config) ? read(config) : std::string();
  if (before == active) return {L"模型目录已是最新。", false};
  ensure(fs::exists(path) == existed && (existed ? read(path) : "") == before,
         "模型目录已被其他程序改动，请重试。");
  ensure((fs::exists(config) ? read(config) : "") == configBefore,
         "配置已被其他程序改动，请重试。");
  atomic(path, active);
  const bool api = yilai_config_mode(configBefore.c_str()) == 1;
  return {L"已更新 " + std::to_wstring(incoming["models"].size()) +
          L" 个模型。" + (api ? L"请重新打开 Codex。" : L"配置易来 API 后生效。"), false};
}
RunResult installModelCatalog(const fs::path &root, const std::string &data) {
  char *error = nullptr;
  std::unique_ptr<YilaiOperationLock, decltype(&yilai_operation_unlock)> lock(
      yilai_operation_lock(utf8(root.wstring()).c_str(), &error), yilai_operation_unlock);
  Buffer detail(error, yilai_config_free);
  ensure(lock != nullptr, detail ? detail.get() : "无法取得操作锁");
  return writeModelCatalog(root, data);
}
static RunResult perform(Action action, const fs::path &root,
                         const std::wstring &input, bool probeRuntime,
                         OperationLog &log,
                         const fs::path &runtimeOverride) {
  log.step("lock_operation", "检查其他配置器操作");
  char *lockError = nullptr;
  std::unique_ptr<YilaiOperationLock, decltype(&yilai_operation_unlock)> operationLock(
      yilai_operation_lock(utf8(root.wstring()).c_str(), &lockError), yilai_operation_unlock);
  Buffer lockDetail(lockError, yilai_config_free);
  ensure(operationLock != nullptr, lockDetail ? lockDetail.get() : "无法取得操作锁");
  const auto config = root / L"config.toml";
  if (action == Action::UpdateModels) {
    log.step("download_catalog", "下载并校验模型目录");
    return writeModelCatalog(root, downloadModels().data);
  }
  if (action == Action::RepairHistory) {
    log.step("repair_history", "修复旧对话归属");
    char *error = nullptr;
    Buffer result(yilai_repair_history(utf8(root.wstring()).c_str(), &error), yilai_config_free);
    Buffer detail(error, yilai_config_free);
    ensure(result != nullptr, detail ? detail.get() : "旧对话修复失败");
    auto report = Json::parse(result.get());
    return {wide(report.at("message").get<std::string>()), report.at("warning").get<bool>()};
  }
  if (action == Action::Official) {
    log.step("official_config", "切换官方连接");
    regular(config);
    const bool hadConfig = fs::exists(config);
    const auto before = hadConfig ? read(config) : "";
    ensure(before.find('\0') == std::string::npos,
           "Configuration contains NUL bytes");
    const auto prepared = preserveDesktopMode(root, before);
    char *error = nullptr;
    Buffer output(yilai_configure_official(prepared.c_str(), &error),
                  yilai_config_free);
    Buffer detail(error, yilai_config_free);
    ensure(output != nullptr, detail ? detail.get() : "官方配置失败");
    const std::string after(output.get());
    log.step("write_config", "写入连接配置");
    ensure(fs::exists(config) == hadConfig && (hadConfig ? read(config) : "") == before,
           "配置已被其他程序改动，请关闭后重试。");
    atomic(config, after);
    return {L"已切换到官方。请重新打开 Codex。", false};
  }
  if (action == Action::Cleanup) {
    log.step("rename_config", "停用旧配置");
    regular(config);
    if (!fs::exists(config))
      return {L"没有需要重置的配置。填写 API Key 后即可切换。", false};
    auto disabled = config;
    disabled += L".disabled-" +
                std::to_wstring(std::chrono::high_resolution_clock::now()
                                    .time_since_epoch()
                                    .count());
    if (!MoveFileW(config.c_str(), disabled.c_str()))
      throw std::runtime_error(windowsFailure("无法停用旧配置", GetLastError()));
    return {L"旧配置已停用。填写 API Key 后可重新切换。", false};
  }
  log.step("prepare_config", "准备连接配置");
  regular(config);
  const bool hadConfig = fs::exists(config);
  const auto before = hadConfig ? read(config) : "";
  ensure(before.find('\0') == std::string::npos,
         "Configuration contains NUL bytes");
  std::wstring key = input;
  auto start = key.find_first_not_of(L" \t\r\n");
  key = start == std::wstring::npos
            ? L""
            : key.substr(start, key.find_last_not_of(L" \t\r\n") - start + 1);
  ensure(key.find(L'\0') == std::wstring::npos, "API key contains NUL bytes");
  const auto prepared = preserveDesktopMode(root, before);
  char *error = nullptr;
  Buffer result(
      yilai_configure_api(prepared.c_str(), utf8(key).c_str(), &error),
      yilai_config_free);
  Buffer detail(error, yilai_config_free);
  ensure(result != nullptr,
         detail ? detail.get() : "Configuration update failed");
  const auto catalogPath = root / L"yilai-model-catalog.json";
  regular(catalogPath);
  const bool hadCatalog = fs::exists(catalogPath);
  const auto catalogBefore = hadCatalog ? read(catalogPath) : "";
  std::string catalogAfter(yilai_model_catalog());
  if (hadCatalog) {
    try {
      std::string active;
      const auto cached = updates::catalog(catalogBefore, &active);
      updates::additive(updates::catalog(catalogAfter), cached);
      catalogAfter = std::move(active);
    } catch (...) { /* Invalid old catalogs fall back to the bundled catalog. */ }
  }
  char *catalogError = nullptr;
  Buffer withCatalog(yilai_configure_catalog_data(result.get(), utf8(catalogPath.wstring()).c_str(), catalogAfter.c_str(), &catalogError), yilai_config_free);
  Buffer catalogDetail(catalogError, yilai_config_free);
  ensure(withCatalog != nullptr, catalogDetail ? catalogDetail.get() : "模型目录配置失败");
  const std::string after(withCatalog.get());
  ensure((fs::exists(config) ? read(config) : "") == before,
         "配置已被其他程序改动，请关闭后重试。");
  const auto authPath = root / L"auth.json";
  regular(authPath);
  const bool hadAuth = fs::exists(authPath);
  const auto authBefore = hadAuth ? read(authPath) : "";
  bool wroteConfig = false, removedAuth = false, wroteCatalog = false;
  std::wstring historyIssue;
  try {
    log.step("write_catalog", "写入模型目录");
    ensure(fs::exists(catalogPath) == hadCatalog && (hadCatalog ? read(catalogPath) : "") == catalogBefore, "模型目录已被其他程序改动");
    atomic(catalogPath, catalogAfter);
    wroteCatalog = true;
    log.step("write_config", "写入连接配置");
    ensure(fs::exists(config) == hadConfig && (hadConfig ? read(config) : "") == before,
           "配置已被其他程序改动，请关闭后重试。");
    atomic(config, after);
    wroteConfig = true;
    log.step("delete_auth", "将旧登录文件移入回收站");
    ensure(fs::exists(authPath) == hadAuth && (hadAuth ? read(authPath) : "") == authBefore,
           "登录文件已被其他程序改动，请关闭后重试。");
    if (hadAuth) {
      recycleFile(authPath);
      removedAuth = true;
    }
    ensure(!fs::exists(authPath),
           "登录文件被重新创建，请完全退出 Codex 和 CC-Switch。");
  } catch (...) {
    const auto failedStage = log.stage, failedLabel = log.label;
    std::string originalError = "未知错误";
    try { throw; } catch (const std::exception &e) { originalError = e.what(); } catch (...) {}
    yilai_diagnostic_event(log.context, "switch_failed", originalError.c_str());
    bool restored = true;
    log.step("rollback_config", "还原连接配置");
    try {
      if (wroteConfig) {
        ensure(fs::exists(config) && read(config) == after,
               "配置已被外部修改，未覆盖外部改动。");
        if (hadConfig)
          atomic(config, before);
        else
          fs::remove(config);
      }
      yilai_diagnostic_event(log.context, "rollback_config", "还原完成");
    } catch (const std::exception &e) {
      restored = false;
      yilai_diagnostic_event(log.context, "rollback_config", e.what());
    }
    log.step("rollback_catalog", "还原模型目录");
    try {
      if (wroteCatalog) {
        ensure(fs::exists(catalogPath) && read(catalogPath) == catalogAfter, "模型目录已被外部修改，未覆盖");
        if (hadCatalog) atomic(catalogPath, catalogBefore);
        else fs::remove(catalogPath);
      }
    } catch (const std::exception &e) {
      restored = false;
      yilai_diagnostic_event(log.context, "rollback_catalog", e.what());
    }
    log.step("rollback_auth", "还原登录文件");
    try {
      if (removedAuth) {
        ensure(!fs::exists(authPath), "登录文件已由外部重新创建，未覆盖外部改动。");
        atomic(authPath, authBefore, false);
      }
      yilai_diagnostic_event(log.context, "rollback_auth", "还原完成");
    } catch (const std::exception &e) {
      restored = false;
      yilai_diagnostic_event(log.context, "rollback_auth", e.what());
    }
    log.step(failedStage.c_str(), failedLabel.c_str());
    if (!restored)
      throw std::runtime_error("切换未完成且回滚不完整，请保留历史备份并联系支持。原始原因：" + originalError);
    throw;
  }
  if (action == Action::Configure) {
    log.step("repair_history", "同步旧对话归属");
    char *historyError = nullptr;
    Buffer historyResult(yilai_repair_history(utf8(root.wstring()).c_str(), &historyError), yilai_config_free);
    Buffer historyDetail(historyError, yilai_config_free);
    if (!historyResult) {
      historyIssue = L"旧对话未同步：" + wide(historyDetail ? historyDetail.get() : "请稍后使用“修复旧对话”重试");
    } else {
      try {
        const auto report = Json::parse(historyResult.get());
        if (report.value("warning", false))
          historyIssue = wide(report.value("message", std::string("部分旧对话未同步")));
      } catch (...) {
        historyIssue = L"旧对话同步结果无法读取，请稍后重试";
      }
    }
  }
  std::string effectiveIssue;
  if (probeRuntime || !runtimeOverride.empty()) {
    log.step("verify_effective", "核验最终生效配置");
    char *sourceError = nullptr;
    const auto runtime = runtimeOverride.empty() ? std::string() : utf8(runtimeOverride.wstring());
    std::unique_ptr<YilaiConfigSources, decltype(&yilai_sources_finish)> sources(
        yilai_sources_inspect(utf8(root.wstring()).c_str(), runtime.c_str(),
                              &sourceError),
        yilai_sources_finish);
    Buffer sourceDetail(sourceError, yilai_config_free);
    if (!sources) {
      effectiveIssue = sourceDetail ? sourceDetail.get()
                                    : "无法读取 Codex 最终配置";
    } else {
      sourceError = nullptr;
      const auto ok = yilai_sources_verify(sources.get(), utf8(key).c_str(),
                                           &sourceError);
      Buffer verifyDetail(sourceError, yilai_config_free);
      if (!ok)
        effectiveIssue = verifyDetail ? verifyDetail.get()
                                      : "无法确认最终生效配置";
    }
  }
  if (!effectiveIssue.empty()) {
    Buffer clean(yilai_diagnostic_sanitize(log.context, effectiveIssue.c_str()),
                 yilai_config_free);
    auto message = L"API 已配置并保留，但功能探测未完全通过：" +
                   wide(clean ? clean.get() : effectiveIssue) +
                   L"。不会回滚连接，请截图此提示。";
    return {message, true};
  }
  if (!historyIssue.empty())
    return {L"API 已配置。" + historyIssue + L" 请重新打开 Codex。", true};
  return {L"API 已配置，最终探测确认连接、模型和生图均已生效。请重新打开 Codex。", false};
}
RunResult run(Action action, const fs::path &root, const std::wstring &input,
              bool probeRuntime, const fs::path &runtimeOverride,
              std::function<void(const std::wstring &)> progress) {
  const char *name = action == Action::Configure ? "configure_api" : action == Action::Official ? "official" : action == Action::RepairHistory ? "repair_history" : action == Action::UpdateModels ? "update_models" : "reset_config";
  OperationLog log{yilai_diagnostic_begin(utf8(root.wstring()).c_str(), name,
                                          utf8(input).c_str())};
  log.progress = std::move(progress);
  try {
    auto result = perform(action, root, input, probeRuntime, log, runtimeOverride);
    yilai_diagnostic_end(log.context, 1, "操作完成");
    return result;
  } catch (const std::exception &error) {
    Buffer clean(yilai_diagnostic_sanitize(log.context, error.what()),
                 yilai_config_free);
    std::string message =
        log.label + "失败：" + (clean ? clean.get() : "错误详情不可用");
    yilai_diagnostic_event(log.context, log.stage.c_str(), message.c_str());
    yilai_diagnostic_finish(log.context, 0, message.c_str());
    throw std::runtime_error(message);
  } catch (...) {
    yilai_diagnostic_end(log.context, 0, "未知错误");
    throw std::runtime_error("操作未完成，发生未知错误。");
  }
}
bool selfTest(std::wstring &error) {
  try {
    ensure(updateSelfTest(error), "Update self-test failed");
    for (auto test : {yilai_config_self_test, yilai_history_repair_self_test, yilai_diagnostic_self_test}) {
      char *detail = nullptr;
      int ok = test(&detail);
      Buffer message(detail, yilai_config_free);
      ensure(ok != 0, message ? message.get() : "Shared self-test failed");
    }
    const auto parent =
        fs::absolute(fs::temp_directory_path()).lexically_normal();
    const auto root =
        parent / (L"YilaiSwitcher-v331-" +
                  std::to_wstring(std::chrono::high_resolution_clock::now()
                                      .time_since_epoch()
                                      .count()));
    ensure(root.parent_path() == parent, "Unsafe test directory");
    fs::create_directories(root);
    struct Cleanup {
      fs::path p;
      ~Cleanup() {
        std::error_code ignored;
        fs::remove_all(p, ignored);
      }
    } cleanup{root};
    const std::string config =
        "model='gpt-6-astra'\nmodel_provider='custom'\nmodel_catalog_json='cc-"
        "switch-model-catalog.json'\n[model_providers.custom]\nname='Other'"
        "\nbase_url='https://other.invalid'\nwire_api='responses'\n";
    const std::string auth = "{\"auth_mode\":\"chatgpt\"}";
    atomic(root / L".codex-global-state.json",
           R"json({"electron-persisted-atom-state":{"agent-mode-by-host-id":{"local":"full-access"}}})json");
    const auto noReplacePath = root / L"no-replace-auth.json";
    atomic(noReplacePath, "existing-auth");
    bool collisionRejected = false;
    try { atomic(noReplacePath, "replacement-auth", false); }
    catch (...) { collisionRejected = true; }
    ensure(collisionRejected && read(noReplacePath) == "existing-auth",
           "Authentication restore overwrote an existing file");
    fs::remove(noReplacePath);
    atomic(noReplacePath, "restored-auth", false);
    ensure(read(noReplacePath) == "restored-auth", "No-replace auth restoration failed");
    fs::remove(noReplacePath);
    atomic(root / L"config.toml", config);
    atomic(root / L"auth.json", auth);
    char *lockFailure = nullptr;
    auto held = yilai_operation_lock(utf8(root.wstring()).c_str(), &lockFailure);
    Buffer lockFailureText(lockFailure, yilai_config_free);
    ensure(held != nullptr, "Cannot establish isolated operation lock");
    bool rejected = false;
    try { run(Action::Configure, root, L"sk-test", false); }
    catch (const std::exception &e) { rejected = std::string(e.what()).find("另一个配置器") != std::string::npos; }
    yilai_operation_unlock(held);
    ensure(rejected && read(root / L"config.toml") == config && read(root / L"auth.json") == auth,
           "Overlapping operation was not rejected without changes");
    atomic(root / L"yilai-model-catalog.json", "old-catalog-sentinel");
    HANDLE locked = CreateFileW((root / L"auth.json").c_str(), GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ensure(locked != INVALID_HANDLE_VALUE, "Cannot lock test auth");
    bool failed = false;
    try {
      run(Action::Configure, root, L"sk-test", false);
    } catch (...) {
      failed = true;
    }
    CloseHandle(locked);
    ensure(failed && read(root / L"config.toml") == config &&
               read(root / L"auth.json") == auth,
           "Auth deletion failure did not roll back configuration");
    ensure(read(root / L"yilai-model-catalog.json") == "old-catalog-sentinel", "Auth failure did not restore catalog");
    const std::string history = "{\"type\":\"session_meta\",\"payload\":{\"id\":\"example\",\"model_provider\":\"custom\"}}\n";
    atomic(root / L"sessions/example.jsonl", history);
    atomic(root / L"unrelated.sqlite", "opaque database sentinel");
    atomic(root / L"unused-history-marker.json", "opaque pending sentinel");
    run(Action::Configure, root, L"sk-test", false);
    ensure(mode(root) == L"易来 API" && !fs::exists(root / L"auth.json"), "API configure did not remove auth");
    ensure(read(root / L"config.toml").find("approval_policy = \"never\"") !=
                   std::string::npos &&
               read(root / L"config.toml")
                       .find("sandbox_mode = \"danger-full-access\"") !=
                   std::string::npos,
           "API configure did not preserve the desktop full-access mode");
    ensure(read(root / L"sessions/example.jsonl") == history && read(root / L"unrelated.sqlite") == "opaque database sentinel" && read(root / L"unused-history-marker.json") == "opaque pending sentinel", "Configuration touched unrelated history files");
    ensure(read(root / L"yilai-model-catalog.json") == yilai_model_catalog(), "Managed catalog not written");
    atomic(root / L"auth.json", auth);
    run(Action::Official, root, L"", false);
    ensure(mode(root) == L"OpenAI 官方" && read(root / L"auth.json") == auth,
           "Official switch did not preserve existing auth");
    ensure(read(root / L"config.toml").find("approval_policy = \"never\"") !=
                   std::string::npos &&
               read(root / L"config.toml")
                       .find("sandbox_mode = \"danger-full-access\"") !=
                   std::string::npos,
           "Official switch did not preserve the desktop full-access mode");
    ensure(read(root / L"sessions/example.jsonl") == history,
           "Official switch changed unrelated history");

    const std::string withNul = config + '\0' + "\n[mcp_servers.preserved]\ncommand='echo'\n";
    atomic(root / L"config.toml", withNul);
    bool nulRejected = false;
    try { run(Action::Official, root, L"", false); }
    catch (const std::exception &e) {
      nulRejected = std::string(e.what()).find("NUL bytes") != std::string::npos;
    }
    ensure(nulRejected && read(root / L"config.toml") == withNul &&
               read(root / L"auth.json") == auth,
           "Official switch did not reject NUL configuration without changes");

    atomic(root / L"config.toml", config);
    atomic(root / L"auth.json", auth);
    atomic(root / L"sessions/broken.jsonl", "not-json\n");
    for (auto action : {Action::Configure, Action::Official}) {
      const auto result = run(action, root, L"sk-test", false);
      ensure(!result.warning && read(root / L"sessions/broken.jsonl") == "not-json\n" &&
                 read(root / L"sessions/example.jsonl") == history,
             "Switch changed history or reported a history warning");
    }
    const std::string broken = "invalid=[configuration";
    atomic(root / L"config.toml", broken);
    atomic(root / L"auth.json", auth);
    const auto historyBefore = read(root / L"sessions/example.jsonl");
    run(Action::Cleanup, root, L"", false);
    ensure(!fs::exists(root / L"config.toml") &&
               read(root / L"auth.json") == auth &&
               read(root / L"sessions/example.jsonl") == historyBefore,
           "Reset changed auth or history");
    size_t preserved = 0;
    for (const auto &item : fs::directory_iterator(root))
      if (item.path().filename().wstring().rfind(L"config.toml.disabled-", 0) ==
              0 &&
          read(item.path()) == broken)
        ++preserved;
    ensure(preserved == 1, "Reset did not preserve configuration bytes");
    run(Action::Cleanup, root, L"", false);
    ensure(!fs::exists(root / L"yilai-switcher-logs"),
           "Error-only diagnostics created a log directory");
    return true;
  } catch (const std::exception &e) {
    error = wide(e.what());
    return false;
  }
}
} // namespace app
