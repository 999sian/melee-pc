/* SPDX-License-Identifier: GPL-3.0-or-later */
// Include the implementation to exercise private state without network or a browser.
#include "../src/pc/updater.cpp"
#include <cassert>
#include <iostream>

static std::string opened_url;
extern "C" bool SDL_OpenURL(const char* url) {
    opened_url = url;
    return true;
}

int main(int argc, char**) {
    using namespace pc::updater;
    if (argc > 1) {
        g_updater_state.status = Status::UpdateAvailable;
        g_updater_state.latest_release.html_url = "https://example.com/release";
        start_download_async();
        assert(opened_url == "https://example.com/release");
        assert(get_state().status == Status::UpdateAvailable);
        std::cout << "PASS: asset-free release opens browser without deadlocking\n";
        return 0;
    }
    // Not SDL_setenv_unsafe: a static SDL would bring its own SDL_OpenURL along.
    static char managed[] = "RECOMPLAUNCHER=1", unmanaged[] = "RECOMPLAUNCHER=0";
    putenv(managed);
    check_for_updates_async();
    assert(managed_externally() && !g_worker.thread.joinable());
    assert(get_state().status == Status::Idle);
    putenv(unmanaged);
    assert(!managed_externally());
    std::cout << "PASS: no update check when RecompLauncher manages the game\n";
    std::string url = "stale URL";
    size_t size = 123;
    assert(select_best_asset({}, url, size).empty());
    assert(url.empty() && size == 0);
#if defined(__linux__) && defined(__x86_64__)
    std::vector<Asset> incompatible{{"Melee-aarch64.AppImage", "arm", 1}};
    assert(select_best_asset(incompatible, url, size).empty());
#endif
    const std::vector<Asset> releases{
        {"Melee-aarch64.AppImage", "linux-arm", 10},
        {"Melee-Windows-arm64.zip", "windows-arm", 20},
        {"Melee-macOS-arm64.zip", "mac-arm", 30},
        {"Melee-x86_64.AppImage", "linux-x86", 40},
        {"Melee-Windows-x86_64.zip", "windows-x86", 50},
        {"Melee-macOS-x86_64.zip", "mac-x86", 60},
        {"Melee-Android-arm64.apk", "android", 70},
        {"Melee-iOS-arm64.ipa", "ios", 80},
        {"melee-linux-x86_64.tar.gz", "tar", 90},
    };
    struct Case {
        const char* platform;
        const char* arch;
        const char* url;
        size_t size;
    };
    for (const auto& c : std::vector<Case>{{"Linux", "arm64", "linux-arm", 10},
             {"Windows", "arm64", "windows-arm", 20}, {"macOS", "arm64", "mac-arm", 30},
             {"Linux", "x86_64", "linux-x86", 40}, {"Windows", "x86_64", "windows-x86", 50},
             {"macOS", "x86_64", "mac-x86", 60}, {"Android", "arm64", "android", 70},
             {"iOS", "arm64", "ios", 80}})
    {
        assert(!select_best_asset(releases, url, size, c.platform, c.arch).empty());
        assert(url == c.url && size == c.size);
    }
    assert(select_best_asset(releases, url, size, "Linux", "riscv64").empty());
    assert(url.empty() && size == 0);
    const std::vector<Asset> checksums{{"Melee-x86_64.AppImage.sha256", "checksum", 1}};
    const std::vector<Asset> tarball{{"melee-linux-x86_64.tar.gz", "tar", 90}};
    const std::vector<Asset> missing_url{{"Melee-x86_64.AppImage", "", 40}};
    assert(select_best_asset(checksums, url, size, "Linux", "x86_64").empty());
    assert(select_best_asset(tarball, url, size, "Linux", "x86_64") == tarball[0].name);
    assert(select_best_asset(missing_url, url, size, "Linux", "x86_64").empty());
    assert(pc::is_update_available(pc::get_app_version(), "v99.0.0"));
    assert(!pc::is_update_available(pc::get_app_version(), pc::get_app_version()));
    std::cout << "PASS: asset selection rejects incompatible releases\n";
#if defined(_WIN32)
    g_updater_state = {};
    g_updater_state.status = Status::UpdateAvailable;
    g_updater_state.latest_release.html_url = "https://example.com/windows-release";
    g_updater_state.target_asset_name = "Melee-Windows-x86_64.zip";
    g_updater_state.target_asset_url = "https://example.com/Melee-Windows-x86_64.zip";
    g_updater_state.download_total_bytes = 50;
    for (int attempt = 0; attempt < 2; ++attempt) {
        opened_url.clear();
        start_download_async();
        if (g_worker.thread.joinable()) {
            g_worker.thread.join();
        }
        assert(opened_url == "https://example.com/windows-release");
        const auto state = get_state();
        assert(state.status == Status::UpdateAvailable);
        assert(state.downloaded_path.empty());
        assert(state.download_progress == 0.0f);
        assert(!state.restart_supported);
    }
    std::cout << "PASS: Windows browser handoff never reports a downloaded file\n";
#endif
}
