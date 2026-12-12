#include "../Windows/Platform.h"
#include "../Sources/ConfigSources/runtime_probe.h"
#include <iostream>
#include "ConfigRewrite.h"
#include "../Windows/Updates.h"
#include "../Sources/Shared/update_protocol.hpp"
#include <fstream>
#include <windows.h>
std::string utf8(const std::wstring &value) {
  if (value.empty()) return {};
  const auto size = WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()),
                                        nullptr, 0, nullptr, nullptr);
  std::string output(size, '\0');
  WideCharToMultiByte(CP_UTF8, 0, value.data(), int(value.size()), output.data(),
                      size, nullptr, nullptr);
  return output;
}
int wmain(int argc, wchar_t **argv) {
  if (argc == 2 && std::wstring(argv[1]) == L"app-self-test") {
    std::wstring error;
    const bool ok = app::selfTest(error);
    if (!ok) std::wcerr << error << '\n';
    return ok ? 0 : 1;
  }
  if (argc != 3 && argc != 4)
    return 2;
  try {
    std::wstring name(argv[1]);
    if (name == L"models") {
      if (argc != 4) return 2;
      std::ifstream input(std::filesystem::path(argv[3]), std::ios::binary);
      if (!input) return 2;
      std::string data((std::istreambuf_iterator<char>(input)), {});
      auto result = app::installModelCatalog(std::filesystem::absolute(argv[2]), data, false);
      std::cout << utf8(result.message) << '\n';
      return 0;
    }
    if (name != L"configure" && name != L"cleanup" && name != L"official" && name != L"update-models") return 2;
    auto action = name == L"configure" ? app::Action::Configure : name == L"official" ? app::Action::Official : name == L"update-models" ? app::Action::UpdateModels : app::Action::Cleanup;
    const auto result = app::run(action, std::filesystem::absolute(argv[2]),
        L"sk-isolated-test-only", false,
        argc == 4 ? (std::wstring(argv[3]) == L"--auto-runtime"
                         ? yilai_sources::locate_runtime()
                         : std::filesystem::path(argv[3]))
                  : std::filesystem::path{});
    std::cout << (result.warning ? "WARNING: " : "OK: ")
              << utf8(result.message) << '\n';
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
