/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "launcher_data.hpp"
#include "disc_open.h"
#include <nod.h>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <memory>
#include <random>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#define fsync _commit
// mkstemp, but wide: Windows reads a char path in the ANSI code page, not as UTF-8.
static int mkstemp(wchar_t* tmpl) {
    if (!_wmktemp(tmpl))
        return -1;
    return _wopen(tmpl, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY, _S_IREAD | _S_IWRITE);
}
#else
#include <unistd.h>
#endif

#if defined(__has_include) && !defined(MELEE_USE_BUILTIN_SHA1)
#if __has_include(<openssl/evp.h>) && !defined(MELEE_USE_BCRYPT)
#define MELEE_USE_OPENSSL 1
#include <openssl/evp.h>
#endif
#endif

#if !defined(MELEE_USE_OPENSSL) && defined(_WIN32)
#define MELEE_USE_BCRYPT 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

namespace launcher {
namespace {
using Disc = std::unique_ptr<NodHandle, decltype(&nod_free)>;
std::string nod_error() {
    const char* message = nod_error_message();
    return message ? message : "Could not read disc image.";
}
Disc open_disc(const std::string& path) {
    NodHandle* handle = nullptr;
    pc_open_nod_disc(path.c_str(), &handle);
    return Disc(handle, nod_free);
}
DiscInfo inspect_handle(NodHandle* disc) {
    NodDiscHeader header{};
    if (nod_disc_header(disc, &header) != NOD_RESULT_OK)
        return {false, "Invalid disc header: " + nod_error()};
    constexpr unsigned char magic[] = {0xc2, 0x33, 0x9f, 0x3d};
    if (std::memcmp(header.gcn_magic, magic, 4) != 0)
        return {false, "Choose a GameCube disc image."};
    if (std::memcmp(header.game_id, "GALP01", 6) == 0 && header.disc_num == 0)
        return {true, "Super Smash Bros. Melee / Europe (PAL) / experimental: runs the USA 1.02 "
                      "game code on PAL data, English (UK) text"};
    if (std::memcmp(header.game_id, "GALE01", 6) != 0) {
        if (std::memcmp(header.game_id, "GAL", 3) == 0)
            return {false,
                "This region is not supported. Choose Melee USA revision 2 (NTSC-U 1.02) "
                "or Europe (PAL)."};
        return {false, "Wrong game. Choose Super Smash Bros. Melee USA revision 2."};
    }
    if (header.disc_version != 2 || header.disc_num != 0)
        return {false, "Unsupported revision. This port requires Melee NTSC-U 1.02 (revision 2)."};
    return {true, "Super Smash Bros. Melee / USA / Revision 2 (1.02)"};
}

class Sha1Hasher {
public:
    bool ok = false;
#if defined(MELEE_USE_OPENSSL)
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx{nullptr, EVP_MD_CTX_free};
    Sha1Hasher() {
        ctx.reset(EVP_MD_CTX_new());
        if (ctx && EVP_DigestInit_ex(ctx.get(), EVP_sha1(), nullptr) == 1) {
            ok = true;
        }
    }
    bool update(const void* data, size_t len) {
        return EVP_DigestUpdate(ctx.get(), data, len) == 1;
    }
    bool finish(std::string& hex) {
        std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
        unsigned len = 0;
        if (EVP_DigestFinal_ex(ctx.get(), digest.data(), &len) != 1)
            return false;
        std::ostringstream ss;
        for (unsigned i = 0; i < len; ++i)
            ss << std::hex << std::setw(2) << std::setfill('0') << unsigned(digest[i]);
        hex = ss.str();
        return true;
    }
#elif defined(MELEE_USE_BCRYPT)
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    std::vector<UCHAR> hashObj;
    Sha1Hasher() {
        if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA1_ALGORITHM, NULL, 0) >= 0) {
            DWORD objSize = 0, dataLen = 0;
            if (BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objSize, sizeof(objSize),
                    &dataLen, 0) >= 0)
            {
                hashObj.resize(objSize);
                if (BCryptCreateHash(hAlg, &hHash, hashObj.data(), objSize, NULL, 0, 0) >= 0) {
                    ok = true;
                }
            }
        }
    }
    ~Sha1Hasher() {
        if (hHash)
            BCryptDestroyHash(hHash);
        if (hAlg)
            BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    bool update(const void* data, size_t len) {
        return BCryptHashData(hHash, (PUCHAR)data, (ULONG)len, 0) >= 0;
    }
    bool finish(std::string& hex) {
        UCHAR digest[20] = {0};
        if (BCryptFinishHash(hHash, digest, sizeof(digest), 0) < 0)
            return false;
        std::ostringstream ss;
        for (unsigned i = 0; i < 20; ++i)
            ss << std::hex << std::setw(2) << std::setfill('0') << unsigned(digest[i]);
        hex = ss.str();
        return true;
    }
#else
    struct Sha1Internal {
        uint32_t state[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
        uint64_t count = 0;
        uint8_t buffer[64] = {0};

        static inline uint32_t rol(uint32_t value, size_t bits) {
            return (value << bits) | (value >> (32 - bits));
        }

        static void transform(uint32_t state[5], const uint8_t buf[64]) {
            uint32_t a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
            uint32_t block[80];
            for (size_t i = 0; i < 16; ++i) {
                block[i] = ((uint32_t)buf[i * 4] << 24) | ((uint32_t)buf[i * 4 + 1] << 16) |
                           ((uint32_t)buf[i * 4 + 2] << 8) | (uint32_t)buf[i * 4 + 3];
            }
            for (size_t i = 16; i < 80; ++i) {
                block[i] = rol(block[i - 3] ^ block[i - 8] ^ block[i - 14] ^ block[i - 16], 1);
            }
            for (size_t i = 0; i < 80; ++i) {
                uint32_t f, k;
                if (i < 20) {
                    f = (b & c) | ((~b) & d);
                    k = 0x5A827999;
                } else if (i < 40) {
                    f = b ^ c ^ d;
                    k = 0x6ED9EBA1;
                } else if (i < 60) {
                    f = (b & c) | (b & d) | (c & d);
                    k = 0x8F1BBCDC;
                } else {
                    f = b ^ c ^ d;
                    k = 0xCA62C1D6;
                }
                uint32_t temp = rol(a, 5) + f + e + k + block[i];
                e = d;
                d = c;
                c = rol(b, 30);
                b = a;
                a = temp;
            }
            state[0] += a;
            state[1] += b;
            state[2] += c;
            state[3] += d;
            state[4] += e;
        }

        void update(const uint8_t* data, size_t len) {
            for (size_t i = 0; i < len; ++i) {
                buffer[count % 64] = data[i];
                count++;
                if ((count % 64) == 0) {
                    transform(state, buffer);
                }
            }
        }

        void finish(uint8_t digest[20]) {
            uint64_t totalBits = count * 8;
            update((const uint8_t*)"\x80", 1);
            while ((count % 64) != 56) {
                update((const uint8_t*)"\0", 1);
            }
            for (int i = 7; i >= 0; --i) {
                uint8_t byte = (totalBits >> (i * 8)) & 0xFF;
                update(&byte, 1);
            }
            for (size_t i = 0; i < 5; ++i) {
                digest[i * 4] = (state[i] >> 24) & 0xFF;
                digest[i * 4 + 1] = (state[i] >> 16) & 0xFF;
                digest[i * 4 + 2] = (state[i] >> 8) & 0xFF;
                digest[i * 4 + 3] = state[i] & 0xFF;
            }
        }
    } sha1;

    Sha1Hasher() { ok = true; }
    bool update(const void* data, size_t len) {
        sha1.update(reinterpret_cast<const uint8_t*>(data), len);
        return true;
    }
    bool finish(std::string& hex) {
        uint8_t digest[20];
        sha1.finish(digest);
        std::ostringstream ss;
        for (unsigned i = 0; i < 20; ++i)
            ss << std::hex << std::setw(2) << std::setfill('0') << unsigned(digest[i]);
        hex = ss.str();
        return true;
    }
#endif
};
}  // namespace

static bool is_content_uri(const std::string& path) {
    return path.rfind("content://", 0) == 0;
}

DiscInfo inspect_disc(const std::string& path) {
    std::error_code ec;
    if (path.empty() || (!is_content_uri(path) && !std::filesystem::is_regular_file(path, ec)))
        return {false, "Disc image is missing or cannot be accessed. Choose a disc to continue."};
    auto disc = open_disc(path);
    if (!disc)
        return {false, "Cannot open disc image: " + nod_error()};
    return inspect_handle(disc.get());
}

Verification verify_disc(
    const std::string& path, std::atomic_bool& cancel, std::atomic_uint& progress) {
    progress = 0;
    if (cancel)
        return {VerifyState::Canceled, "Verification canceled."};
    auto disc = open_disc(path);
    if (!disc)
        return {VerifyState::Error, nod_error()};
    auto info = inspect_handle(disc.get());
    if (!info.supported)
        return {VerifyState::Error, info.message};
    NodDiscHeader header{};
    if (nod_disc_header(disc.get(), &header) == NOD_RESULT_OK &&
        std::memcmp(header.game_id, "GALP01", 6) == 0)
        return {
            VerifyState::Mismatch, "No reference hash for the PAL disc; it will run unverified."};
    // Redump DAT: libretro/libretro-database, metadat/redump/Nintendo - GameCube.dat
    // Super Smash Bros. Melee (USA) (En,Ja) (Rev 2), decoded ISO size 1459978240.
    constexpr uint64_t expected_size = 1459978240;
    constexpr char expected_sha1[] = "d4e70c064cc714ba8400a849cf299dbd1aa326fc";
    auto size = nod_disc_size(disc.get());
    if (size != expected_size)
        return {
            VerifyState::Mismatch, "Disc size does not match the original USA revision 2 image."};
    Sha1Hasher hash;
    if (!hash.ok)
        return {VerifyState::Error, "Could not initialize disc verification."};
    if (nod_seek(disc.get(), 0, SEEK_SET) < 0)
        return {VerifyState::Error, nod_error()};
    std::vector<uint8_t> buffer(1024 * 1024);
    uint64_t total = 0;
    while (total < size) {
        if (cancel)
            return {VerifyState::Canceled, "Verification canceled."};
        auto count =
            nod_read(disc.get(), buffer.data(), std::min<uint64_t>(buffer.size(), size - total));
        if (count <= 0)
            return {VerifyState::Error, "Disc read failed during verification: " + nod_error()};
        if (!hash.update(buffer.data(), count))
            return {VerifyState::Error, "Could not hash disc data."};
        total += count;
        progress = static_cast<unsigned>(total * 100 / size);
    }
    if (cancel)
        return {VerifyState::Canceled, "Verification canceled."};
    std::string hex;
    if (!hash.finish(hex))
        return {VerifyState::Error, "Could not finish disc verification."};
    if (hex != expected_sha1)
        return {VerifyState::Mismatch,
            "Hash mismatch. This image differs from the original USA revision 2 disc."};
    return {VerifyState::Verified, "Verified / matches the original USA revision 2 disc."};
}

static bool is_quoted(const std::string& value) {
    std::istringstream in(value);
    std::string content;
    return value.rfind('"', 0) == 0 && in >> std::quoted(content) &&
           in.peek() == std::istringstream::traits_type::eof();
}

std::string option_row(const std::string& key_value) {
    // A line break would start a second row, and with it another setting.
    if (key_value.find_first_of("\r\n") != std::string::npos)
        return {};
    const auto equals = key_value.find('=');
    if (equals == std::string::npos)
        return key_value;
    const std::string key = key_value.substr(0, equals), value = key_value.substr(equals + 1);
    std::ostringstream row;
    row << key << ' ';
    // The keys read_preferences() reads with std::quoted.
    if ((key == "disc" || key == "net_name" || key == "net_target") && !is_quoted(value))
        row << std::quoted(value);
    else
        row << value;
    return row.str();
}

void read_preferences(std::istream& file, Preferences& prefs) {
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "net_name" || key == "net_target") {
            std::string value;
            if (row >> std::quoted(value)) {
                bool valid = value.size() <= (key == "net_name" ? 8u : 17u);
                for (char& c : value) {
                    if (c >= 'a' && c <= 'z')
                        c -= 'a' - 'A';
                    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                            (key == "net_target" && c == '#')))
                        valid = false;
                }
                if (valid && (key != "net_name" || !value.empty()))
                    (key == "net_name" ? prefs.net_name : prefs.net_target) = value;
            }
        } else if (key == "net_delay" || key == "net_port") {
            int value;
            if (row >> value && value >= (key == "net_delay" ? -1 : 0) &&
                value <= (key == "net_delay" ? 4 : 65535))
                (key == "net_delay" ? prefs.net_delay : prefs.net_port) = value;
        } else if (key == "menu_button") {
            int value;
            if (row >> value && value >= 0 && value < SDL_GAMEPAD_BUTTON_COUNT)
                prefs.menu_button = value;
        } else if (key == "keys") {
            auto keys = prefs.keys;
            bool valid = true;
            for (int& code : keys) {
                if (!(row >> code) || code < 0 || code >= SDL_SCANCODE_COUNT ||
                    code == SDL_SCANCODE_F1 || code == SDL_SCANCODE_ESCAPE)
                    valid = false;
            }
            if (valid)
                prefs.keys = keys;
        } else if (key == "disc") {
            std::string value;
            if (row >> std::quoted(value))
                prefs.disc = value;
        } else if (key == "vsync" || key == "fullscreen") {
            int value;
            if (row >> value && (value == 0 || value == 1))
                (key == "vsync" ? prefs.vsync : prefs.fullscreen) = value;
        } else if (key == "widescreen") {
            int value;
            if (row >> value && value >= 0 && value <= 2)
                prefs.widescreen = value;
        } else if (key == "mute" || key == "fps") {
            int value;
            if (row >> value && (value == 0 || value == 1))
                (key == "mute" ? prefs.mute : prefs.fps) = value;
        } else if (key == "render_scale" || key == "volume") {
            float value;
            if (row >> value && std::isfinite(value) && value >= 0 &&
                value <= (key == "volume" ? 1 : 10))
                (key == "volume" ? prefs.volume : prefs.render_scale) = value;
        } else if (key == "filter_mode") {
            int value;
            if (row >> value && value >= 0 && value <= 3)
                prefs.filter_mode = value;
        } else if (key == "backend") {
            int value;
            if (row >> value && value >= 0 && value <= 3)
                prefs.backend = value;
        } else if (key == "msaa") {
            // Only 1x and 4x exist on this renderer; see aurora's clamp.
            int value;
            if (row >> value && (value == 1 || value == 4))
                prefs.msaa = value;
        } else if (key == "anisotropy") {
            int value;
            if (row >> value &&
                (value == 1 || value == 2 || value == 4 || value == 8 || value == 16))
                prefs.anisotropy = value;
        } else if (key == "scale") {
            float value;
            if (row >> value && std::isfinite(value) && value >= 0.75f && value <= 2.0f)
                prefs.scale = value;
        } else if (key == "check_updates" || key == "custom_textures" || key == "unlock_all" ||
                   key == "frozen_stadium" || key == "free_camera" || key == "ucf" ||
                   key == "cstick_1p" || key == "reverb" || key == "dsu")
        {
            int value;
            if (row >> value && (value == 0 || value == 1)) {
                if (key == "check_updates")
                    prefs.check_updates = value;
                else if (key == "custom_textures")
                    prefs.custom_textures = value;
                else if (key == "unlock_all")
                    prefs.unlock_all = value;
                else if (key == "frozen_stadium")
                    prefs.frozen_stadium = value;
                else if (key == "free_camera")
                    prefs.free_camera = value;
                else if (key == "ucf")
                    prefs.ucf = value;
                else if (key == "cstick_1p")
                    prefs.cstick_1p = value;
                else if (key == "reverb")
                    prefs.reverb = value;
                else if (key == "dsu")
                    prefs.dsu = value;
            }
        } else if (key == "hud_mode") {
            int value;
            if (row >> value && (value == 0 || value == 1))
                prefs.hud_mode = value;
        } else if (key == "music_volume" || key == "sfx_volume") {
            float value;
            if (row >> value && std::isfinite(value) && value >= 0.0f && value <= 1.0f)
                (key == "music_volume" ? prefs.music_volume : prefs.sfx_volume) = value;
        } else if (key == "install_id") {
            uint64_t value;
            if (row >> std::hex >> value)
                prefs.install_id = value;
        }
    }
}

Preferences load_preferences(const std::filesystem::path& path) {
    Preferences prefs;
    std::ifstream file(path);
    read_preferences(file, prefs);
    return prefs;
}

bool save_preferences(
    const std::filesystem::path& path, const Preferences& prefs, std::string& error) {
    // A sibling temporary file keeps replacement atomic on the preference filesystem.
    std::filesystem::path::string_type pattern =
        (std::filesystem::path(path) += ".XXXXXX").native();
    int fd = mkstemp(pattern.data());
    if (fd < 0) {
        error = "Could not save launcher settings: " + std::string(std::strerror(errno));
        return false;
    }
    std::ostringstream text;
    text << "net_name " << std::quoted(prefs.net_name) << "\nnet_target "
         << std::quoted(prefs.net_target) << "\nnet_delay " << prefs.net_delay << "\nnet_port "
         << prefs.net_port << "\n";
    text << "disc " << std::quoted(prefs.disc) << "\nvsync " << prefs.vsync << "\nfullscreen "
         << prefs.fullscreen << "\nscale " << prefs.scale << '\n'
         << "render_scale " << prefs.render_scale << "\nvolume " << prefs.volume << "\nmsaa "
         << prefs.msaa << "\nanisotropy " << prefs.anisotropy << "\nwidescreen " << prefs.widescreen
         << "\nmute " << prefs.mute << "\nfps " << prefs.fps << "\nfilter_mode "
         << prefs.filter_mode << "\nbackend " << prefs.backend << "\ncheck_updates "
         << prefs.check_updates << "\ncustom_textures " << prefs.custom_textures << "\nunlock_all "
         << prefs.unlock_all << "\nhud_mode " << prefs.hud_mode << "\nfrozen_stadium "
         << prefs.frozen_stadium << "\nfree_camera " << prefs.free_camera << "\nucf " << prefs.ucf
         << "\ncstick_1p " << prefs.cstick_1p << "\nmusic_volume " << prefs.music_volume
         << "\nsfx_volume " << prefs.sfx_volume << "\ninstall_id " << std::hex << prefs.install_id
         << std::dec << '\n';
    text << "reverb " << prefs.reverb << '\n'
         << "menu_button " << prefs.menu_button << '\n'
         << "keys";
    for (int code : prefs.keys)
        text << ' ' << code;
    text << '\n';
    text << "dsu " << prefs.dsu << '\n';
    auto data = text.str();
    size_t done = 0;
    bool ok = true;
    while (done < data.size()) {
        auto n = write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            ok = false;
            break;
        }
        done += n;
    }
    if (ok && fsync(fd) != 0)
        ok = false;
    if (close(fd) != 0)
        ok = false;
    std::error_code ec;
    if (ok) {
        std::filesystem::rename(pattern, path, ec);
        ok = !ec;
    }
    if (!ok) {
        std::filesystem::remove(pattern, ec);
        error = "Could not save launcher settings.";
    }
    return ok;
}

bool configure_preferences(const std::filesystem::path& path,
    const std::vector<std::string>& option_rows, Preferences& prefs, std::string& error) {
    const Preferences loaded = prefs = load_preferences(path);
    for (const auto& option : option_rows) {
        std::istringstream row(option);
        read_preferences(row, prefs);
    }
    if (prefs.install_id == 0)
        prefs.install_id = std::random_device{}() | uint64_t(std::random_device{}()) << 32 | 1;
    return prefs == loaded || save_preferences(path, prefs, error);
}
}  // namespace launcher
