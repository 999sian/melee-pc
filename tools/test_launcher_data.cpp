#include "pc/launcher_data.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <future>
#include <sstream>
#include <thread>
#include <unistd.h>

// Disc-open diagnostics are supplied by the game executable in production.
extern "C" void pc_log_line(const char*, ...) {}

int main(int argc, char** argv) {
    using namespace launcher;
    auto dir = std::filesystem::temp_directory_path() /
               ("melee-launcher-test-" + std::to_string(getpid()));
    std::filesystem::create_directories(dir);
    assert(!inspect_disc("").supported);
    assert(!inspect_disc((dir / "missing.iso").string()).supported);
    auto image = dir / "disc with spaces.iso";
    std::string bytes(0x10000, '\0');
    bytes.replace(0, 6, "GALE01");
    bytes[7] = 1;
    bytes.replace(0x1c, 4, "\xc2\x33\x9f\x3d", 4);
    auto write_image = [&] {
        std::ofstream f(image, std::ios::binary);
        f.write(bytes.data(), bytes.size());
    };
    write_image();
    assert(!inspect_disc(image.string()).supported);
    bytes[7] = 2;
    bytes.replace(0, 6, "GZ2E01");
    write_image();
    assert(!inspect_disc(image.string()).supported);
    bytes.replace(0, 6, "GALE01");
    write_image();
    assert(inspect_disc(image.string()).supported);
    std::atomic_bool cancel{true};
    std::atomic_uint progress{0};
    assert(verify_disc(image.string(), cancel, progress).state == VerifyState::Canceled);
    cancel = false;
    assert(verify_disc(image.string(), cancel, progress).state != VerifyState::Verified);
    std::filesystem::resize_file(image, 1459978240);
    auto worker = std::async(
        std::launch::async, [&] { return verify_disc(image.string(), cancel, progress); });
    while (
        progress < 1 && worker.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
    {
    }
    cancel = true;
    assert(worker.get().state == VerifyState::Canceled);
    cancel = false;
    assert(verify_disc(image.string(), cancel, progress).state == VerifyState::Mismatch);
    auto config = dir / "launcher.cfg";
    auto prefs = load_preferences(config);
    assert(prefs.disc.empty() && prefs.vsync && !prefs.fullscreen && prefs.scale == 1.0f &&
           !prefs.free_camera);
    prefs.disc = (dir / "quoted \"disc\".iso").string();
    prefs.net_name = "ALICE";
    prefs.net_target = "BOB#ABCD";
    prefs.net_delay = 3;
    prefs.net_port = 42123;
    prefs.fullscreen = true;
    prefs.scale = 1.25f;
    std::string error;
    assert(save_preferences(config, prefs, error));
    auto loaded = load_preferences(config);
    assert(loaded.net_name == "ALICE" && loaded.net_target == "BOB#ABCD");
    assert(loaded.net_delay == 3 && loaded.net_port == 42123);
    assert(loaded.disc == prefs.disc && loaded.fullscreen && loaded.scale == 1.25f &&
           !loaded.free_camera);
    {
        std::ofstream f(config);
        f << "scale nan\nvsync rubbish\n";
    }
    loaded = load_preferences(config);
    assert(loaded.scale == 1.0f && loaded.vsync);
    {
        std::ofstream f(config);
        f << "scale 2\n";
    }
    assert(load_preferences(config).scale == 2.0f);  // #146: Interface size reaches 200%
    {
        std::ofstream f(config);
        f << "scale 2.25\n";
    }
    assert(load_preferences(config).scale == 1.0f);
    {
        std::ofstream f(config);
        f << "render_scale 10\nmsaa 4\nanisotropy 8\nvolume 0.4\nmute 1\nfps 1\nfilter_mode "
             "2\nbackend 2\n";
    }
    loaded = load_preferences(config);
    // A file from before the reverb setting existed keeps reverb on.
    assert(loaded.backend == 2 && loaded.reverb);
    assert(save_preferences(config, loaded, error));
    {
        std::ifstream f(config);
        std::string saved((std::istreambuf_iterator<char>(f)), {});
        assert(saved.find("render_scale 10\n") != std::string::npos);
        assert(saved.find("volume 0.4\n") != std::string::npos);
        assert(saved.find("msaa 4\n") != std::string::npos);
        assert(saved.find("filter_mode 2\n") != std::string::npos);
        assert(saved.find("backend 2\n") != std::string::npos);
        assert(saved.find("custom_textures 1\n") != std::string::npos);
        assert(saved.find("unlock_all 0\n") != std::string::npos);
        assert(saved.find("hud_mode 0\n") != std::string::npos);
        assert(saved.find("frozen_stadium 0\n") != std::string::npos);
        assert(saved.find("free_camera 0\n") != std::string::npos);
        assert(saved.find("cstick_1p 0\n") != std::string::npos);
        assert(saved.find("music_volume 1\n") != std::string::npos);
        assert(saved.find("sfx_volume 1\n") != std::string::npos);
        assert(saved.find("reverb 1\n") != std::string::npos);
    }
    {
        std::ofstream f(config);
        f << "custom_textures 0\nunlock_all 1\nhud_mode 1\nfrozen_stadium 1\nfree_camera "
             "1\nmusic_volume "
             "0.75\nsfx_volume 0.5\nreverb 0\n";
    }
    loaded = load_preferences(config);
    assert(!loaded.custom_textures && loaded.unlock_all && loaded.hud_mode == 1 &&
           loaded.frozen_stadium && loaded.free_camera && !loaded.reverb);
    assert(std::abs(loaded.music_volume - 0.75f) < 0.001f);
    assert(std::abs(loaded.sfx_volume - 0.5f) < 0.001f);
    assert(save_preferences(config, loaded, error) && !load_preferences(config).reverb);
    // msaa 8 is the dangerous one: Dawn aborts device creation on it.
    {
        std::ofstream f(config);
        f << "render_scale -1\nmsaa 8\nanisotropy 32\nvolume 2\nmute 9\nfps -1\nfilter_mode "
             "99\nbackend 99\nreverb 9\n";
    }
    loaded = load_preferences(config);
    assert(loaded.render_scale == 0 && loaded.msaa == 1 && loaded.anisotropy == 16 &&
           loaded.filter_mode == 0 && loaded.backend == 0);
    assert(loaded.volume == 1 && !loaded.mute && !loaded.fps && loaded.reverb);
    for (int mode = 0; mode <= 2; ++mode) {
        loaded.widescreen = mode;
        assert(save_preferences(config, loaded, error));
        assert(load_preferences(config).widescreen == mode);
    }
    {
        std::ofstream f(config);
        f << "widescreen -1\nwidescreen 99\n";
    }
    assert(load_preferences(config).widescreen == 0);
    loaded.check_updates = false;
    assert(save_preferences(config, loaded, error));
    assert(!load_preferences(config).check_updates);
    loaded.check_updates = true;
    assert(save_preferences(config, loaded, error));
    assert(load_preferences(config).check_updates);
    loaded.free_camera = false;
    assert(save_preferences(config, loaded, error));
    assert(!load_preferences(config).free_camera);
    loaded.free_camera = true;
    assert(save_preferences(config, loaded, error));
    assert(load_preferences(config).free_camera);
    loaded.cstick_1p = true;
    assert(save_preferences(config, loaded, error));
    assert(load_preferences(config).cstick_1p);
    loaded.keys[0] = SDL_SCANCODE_LCTRL;
    loaded.keys[1] = SDL_SCANCODE_UNKNOWN;
    loaded.menu_button = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    assert(save_preferences(config, loaded, error));
    auto controls = load_preferences(config);
    assert(controls.keys[0] == SDL_SCANCODE_LCTRL && controls.keys[1] == SDL_SCANCODE_UNKNOWN);
    assert(controls.menu_button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    {
        std::ofstream f(config);
        f << "keys 9999 1\nmenu_button -1\n";
    }
    controls = load_preferences(config);
    assert(controls.keys == default_keys);
    assert(controls.menu_button == SDL_GAMEPAD_BUTTON_BACK);
    // --set rows go over the loaded file; a bad value leaves the setting alone.
    auto overridden = load_preferences(config);
    overridden.volume = 0.5f;
    std::istringstream rows("msaa 4\nvsync 0\nvolume 9\nunknown 1\n");
    read_preferences(rows, overridden);
    assert(overridden.msaa == 4 && !overridden.vsync && overridden.volume == 0.5f);
    // --set KEY=VALUE: a string value is quoted for the parser, a number is not.
    auto set_option = [&](const std::string& key_value) {
        std::istringstream row(option_row(key_value));
        read_preferences(row, overridden);
    };
    for (const char* path :
        {"/tmp/Melee Images/game=a.iso", R"(C:\Melee Images\new\game.iso)",
            R"(\\server\share\game.iso)", R"(/tmp/a "quoted" disc.iso)", R"("half quoted.iso)", ""})
    {
        set_option(std::string("disc=") + path);
        assert(overridden.disc == path);
    }
    set_option(R"(disc="C:\\Melee Images\\game.iso")");  // already as launcher.cfg has it
    assert(overridden.disc == R"(C:\Melee Images\game.iso)");
    set_option("net_name=bob");
    set_option("net_target=\"BOB#ABCD\"");
    assert(overridden.net_name == "BOB" && overridden.net_target == "BOB#ABCD");
    set_option("net_name=");  // a name is required, a friend's code is not
    set_option("net_target=");
    assert(overridden.net_name == "BOB" && overridden.net_target.empty());
    set_option("volume=0.25");
    assert(option_row("volume=0.25") == "volume 0.25" && overridden.volume == 0.25f);
    // A line break in the key or the value must not reach another setting.
    for (const char* option : {"disc=a\nvsync 1", "msaa=1\nvsync 1", "vsync 1\nmsaa=1",
             "vsync\nfullscreen=1", "msaa=1\n", "msaa=1\r", "disc=a\r\nvsync 1"})
    {
        const auto before = overridden;
        set_option(option);
        assert(option_row(option).empty() && overridden == before);
    }
    assert(!save_preferences(dir / "missing" / "config", prefs, error));
    assert(!error.empty());
    // --set is saved at the start, without waiting for a disc.
    std::filesystem::remove(config);
    Preferences started;
    assert(configure_preferences(config, {"msaa 4"}, started, error));
    loaded = load_preferences(config);
    assert(loaded.msaa == 4 && loaded.install_id != 0);  // a new install, in the same save
    assert(configure_preferences(config, {"vsync 0"}, started, error));
    assert(!load_preferences(config).vsync && load_preferences(config).msaa == 4);
    assert(load_preferences(config).install_id == loaded.install_id);
    assert(configure_preferences(config, {"install_id rubbish"}, started, error));
    assert(load_preferences(config).install_id == loaded.install_id);
    assert(configure_preferences(config, {"install_id 1f"}, started, error));
    assert(load_preferences(config).install_id == 0x1f);
    // Nothing changed: a save would drop the comment.
    {
        std::ofstream f(config, std::ios::app);
        f << "# mine\n";
    }
    const auto size = std::filesystem::file_size(config);
    assert(configure_preferences(config, {}, started, error));
    assert(configure_preferences(config, {"vsync 0", "msaa 3", "unknown 1"}, started, error));
    assert(std::filesystem::file_size(config) == size);
    error.clear();
    assert(!configure_preferences(dir / "missing" / "config", {"msaa 4"}, started, error));
    assert(!error.empty() && started.msaa == 4);  // still used for this start
    // A folder name outside any one ANSI code page, as a Windows user name can be.
    const auto unicode_dir = dir / u8"Zoë Łódź メレー";
    std::filesystem::create_directories(unicode_dir);
    assert(configure_preferences(unicode_dir / "launcher.cfg", {"msaa 4"}, started, error));
    assert(load_preferences(unicode_dir / "launcher.cfg").msaa == 4);
    assert(configure_preferences(unicode_dir / "launcher.cfg", {"msaa 1"}, started, error));
    assert(load_preferences(unicode_dir / "launcher.cfg").msaa == 1);
    std::filesystem::remove_all(dir);
    std::cout << "PASS: disc validation, cancellation, mismatch, preferences and write errors\n";
    if (argc > 1) {
        auto info = inspect_disc(argv[1]);
        std::cout << info.message << '\n';
        if (!info.supported)
            return 1;
        auto check = verify_disc(argv[1], cancel, progress);
        std::cout << check.message << '\n';
        if (check.state == VerifyState::Error || check.state == VerifyState::Canceled)
            return 1;
    }
}
