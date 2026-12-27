#ifdef __EMSCRIPTEN__
#include <emscripten.h>
extern "C" void browser_yield(void);
EM_JS(void, browser_graphics_progress, (unsigned done, unsigned total), {
  Module.onGraphicsPreparation?.(done, total);
});
#endif
#include "pipeline_cache.hpp"

#include "clear.hpp"
#include "frame_packet.hpp"
#include "resources.hpp"
#include "hash.hpp"
#include "../gx/pipeline.hpp"
#include "../gx/uber_shader.hpp"
#include "../io.hpp"
#ifdef AURORA_ENABLE_RMLUI
#include "../rmlui/pipeline.hpp"
#endif
#include "../sqlite_utils.hpp"
#include "../webgpu/gpu.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <functional>
#include <limits>
#include <mutex>
#include <memory>
#include <optional>
#include <ranges>
#include <variant>
#include <thread>
#include <vector>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_thread.h>
#include <absl/container/flat_hash_map.h>
#include <absl/container/flat_hash_set.h>
#include <aurora/gfx.h>
#include <aurora/performance.h>
#include <fmt/format.h>
#include <tracy/Tracy.hpp>

namespace aurora::gfx {
static Module Log("aurora::gfx::pipeline_cache");

constexpr int PipelineCacheSchema = 1;
#ifdef __ANDROID__
constexpr const char* InitialPipelineCacheName = "android_initial_pipeline_cache.db";
#else
constexpr const char* InitialPipelineCacheName = "initial_pipeline_cache.db";
#endif
constexpr const char* SdlVfsName = "aurora_pipeline_cache_sdl_vfs";

using NewPipelineCallback = std::function<CompiledPipeline()>;

struct PendingPipeline {
  PipelineRef hash;
  NewPipelineCallback create;
};

struct PipelineCacheWrite {
  ShaderType type;
  PipelineRef hash;
  uint32_t configVersion = 0;
  ByteBuffer config;
  uint32_t firstFrameUsed = UINT32_MAX;
  bool deviceBuilt = false; // only marks (type, hash) in pipeline_device
  uint64_t scene = 0; // only records a GX scene association
};

using SavedPipelineConfig = std::variant<gx::PipelineConfig, clear::PipelineConfig
#ifdef AURORA_ENABLE_RMLUI
                                         ,
                                         rmlui::PipelineConfig
#endif
                                         >;

struct KnownPipeline {
  ShaderType type;
  SavedPipelineConfig config;
  uint32_t firstFrameUsed;
};

struct SdlVfsSqliteFile {
  sqlite3_file base;
  SDL_IOStream* io = nullptr;
};

static std::mutex g_pipelineMutex;
static bool g_hasPipelineThread = false;
static size_t g_pipelinesPerFrame = 0;
// For synchronous pipeline fallback (OpenGL)
#if defined(NDEBUG) && !defined(__ANDROID__)
constexpr size_t BuildPipelinesPerFrame = 5;
#else
constexpr size_t BuildPipelinesPerFrame = 1;
#endif
static std::vector<std::thread> g_pipelineThreads;
static std::atomic_bool g_pipelineThreadEnd = false;
static std::condition_variable g_pipelineQueueCv;
static std::condition_variable g_pipelineReadyCv;
static absl::flat_hash_map<PipelineRef, CompiledPipeline> g_pipelines;
static absl::flat_hash_map<HashType, KnownPipeline> g_knownPipelines;
static std::optional<uint64_t> g_pipelineLayoutKey;
static std::deque<PendingPipeline> g_pipelineQueue;
static std::deque<PendingPipeline> g_backgroundPipelineQueue;
static std::deque<PipelineRef> g_sceneWarmup; // the scene's own rows of that queue, in order; same mutex
static absl::flat_hash_set<PipelineRef> g_pendingPipelines;
static uint64_t g_pipelineScene = 0; // guarded by g_pipelineMutex
static absl::flat_hash_map<uint64_t, absl::flat_hash_set<HashType>> g_scenePipelines;
static std::atomic_bool g_gpuCachePrunePending = false;
/* Android accepts device-built rows and the portable starter inventory.
 * The unrestricted desktop seed previously failed on Adreno; it stays excluded.
 * Only actual successful local compilation marks a row in pipeline_device. */
#if defined(__ANDROID__)
constexpr bool DeviceBuiltRowsOnly = true;
#else
constexpr bool DeviceBuiltRowsOnly = false;
#endif
static std::mutex g_deviceBuiltMutex;
static absl::flat_hash_set<HashType> g_deviceBuilt; // cache keys marked in pipeline_device

static bool env_flag(const char* name) {
  const char* v = std::getenv(name);
  return v != nullptr && *v != '\0' && *v != '0';
}

/* MELEE_PIPELINE_SYNC=1: block the frame on a never-before-seen GX pipeline
 * (the issue #46 stutter) instead of dropping its draw until it compiles.
 * Kept for A/B; skipping is the default. */
static bool g_pipelineSync = false;

/* MELEE_PIPELINE_JOBS=<n>: compile threads. The seed alone is ~12k configs,
 * so one thread takes minutes to turn it into PSOs; anything the game asks
 * for before then is skipped or (sync mode) stalled on. Threads run at low
 * priority so they only take CPU the game is not using. */
static unsigned pipeline_job_count() {
  if (const char* v = std::getenv("MELEE_PIPELINE_JOBS"); v != nullptr && *v != '\0') {
    return static_cast<unsigned>(std::clamp(std::strtoul(v, nullptr, 10), 1ul, 32ul));
  }
#if defined(__ANDROID__)
  /* One, not half the cores: several workers flooded mobile drivers (Adreno
   * libllvm-qglc.so) with concurrent vkCreateGraphicsPipelines until they
   * crashed or ran out of memory. */
  return 1;
#else
  return std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u);
#endif
}

static sqlite3* g_pipelineCacheDb = nullptr;
static sqlite3_stmt* g_pipelineCacheLoadStmt = nullptr;
static sqlite3_stmt* g_pipelineCacheUpsertStmt = nullptr;
static sqlite3_stmt* g_pipelineDeviceStmt = nullptr;
static sqlite3_stmt* g_pipelineSceneStmt = nullptr;
static bool g_pipelineCacheBroken = false;
static std::thread g_pipelineCacheWriterThread;
static std::condition_variable g_pipelineCacheWriterCv;
static std::mutex g_pipelineCacheWriterMutex;
static std::deque<PipelineCacheWrite> g_pipelineCacheWriteQueue;
static bool g_pipelineCacheWriterStop = false;
static int g_sdlVfsRegisterResult = SQLITE_ERROR;

static SdlVfsSqliteFile* sdl_vfs_file(sqlite3_file* file) { return reinterpret_cast<SdlVfsSqliteFile*>(file); }

static sqlite3_vfs* default_vfs(sqlite3_vfs* vfs) { return static_cast<sqlite3_vfs*>(vfs->pAppData); }

static int sdl_vfs_close(sqlite3_file* file) {
  auto* vfsFile = sdl_vfs_file(file);
  if (vfsFile->io != nullptr) {
    SDL_CloseIO(vfsFile->io);
    vfsFile->io = nullptr;
  }
  return SQLITE_OK;
}

static int sdl_vfs_read(sqlite3_file* file, void* buffer, int amount, sqlite3_int64 offset) {
  auto* vfsFile = sdl_vfs_file(file);
  if (vfsFile->io == nullptr || offset < 0 || amount < 0) {
    return SQLITE_IOERR_READ;
  }
  if (SDL_SeekIO(vfsFile->io, offset, SDL_IO_SEEK_SET) < 0) {
    return SQLITE_IOERR_SEEK;
  }

  auto* dst = static_cast<uint8_t*>(buffer);
  int total = 0;
  while (total < amount) {
    const size_t read = SDL_ReadIO(vfsFile->io, dst + total, static_cast<size_t>(amount - total));
    if (read == 0) {
      if (SDL_GetIOStatus(vfsFile->io) == SDL_IO_STATUS_EOF) {
        std::memset(dst + total, 0, static_cast<size_t>(amount - total));
        return SQLITE_IOERR_SHORT_READ;
      }
      return SQLITE_IOERR_READ;
    }
    if (read > static_cast<size_t>(std::numeric_limits<int>::max() - total)) {
      return SQLITE_IOERR_READ;
    }
    total += static_cast<int>(read);
  }
  return SQLITE_OK;
}

static int sdl_vfs_write(sqlite3_file*, const void*, int, sqlite3_int64) { return SQLITE_READONLY; }

static int sdl_vfs_truncate(sqlite3_file*, sqlite3_int64) { return SQLITE_READONLY; }

static int sdl_vfs_sync(sqlite3_file*, int) { return SQLITE_OK; }

static int sdl_vfs_file_size(sqlite3_file* file, sqlite3_int64* size) {
  auto* vfsFile = sdl_vfs_file(file);
  if (vfsFile->io == nullptr || size == nullptr) {
    return SQLITE_IOERR_FSTAT;
  }

  const auto ioSize = SDL_GetIOSize(vfsFile->io);
  if (ioSize < 0) {
    return SQLITE_IOERR_FSTAT;
  }
  *size = static_cast<sqlite3_int64>(ioSize);
  return SQLITE_OK;
}

static int sdl_vfs_lock(sqlite3_file*, int) { return SQLITE_OK; }

static int sdl_vfs_unlock(sqlite3_file*, int) { return SQLITE_OK; }

static int sdl_vfs_check_reserved_lock(sqlite3_file*, int* reserved) {
  if (reserved != nullptr) {
    *reserved = 0;
  }
  return SQLITE_OK;
}

static int sdl_vfs_file_control(sqlite3_file*, int op, void* arg) {
  switch (op) {
  case SQLITE_FCNTL_LOCKSTATE:
    *static_cast<int*>(arg) = SQLITE_LOCK_NONE;
    return SQLITE_OK;
  case SQLITE_FCNTL_HAS_MOVED:
    *static_cast<int*>(arg) = 0;
    return SQLITE_OK;
  case SQLITE_FCNTL_SIZE_HINT:
    return SQLITE_OK;
  default:
    return SQLITE_NOTFOUND;
  }
}

static int sdl_vfs_sector_size(sqlite3_file*) { return 4096; }

static int sdl_vfs_device_characteristics(sqlite3_file*) {
  return SQLITE_IOCAP_IMMUTABLE | SQLITE_IOCAP_UNDELETABLE_WHEN_OPEN;
}

static constexpr sqlite3_io_methods SdlVfsIoMethods{
    .iVersion = 1,
    .xClose = sdl_vfs_close,
    .xRead = sdl_vfs_read,
    .xWrite = sdl_vfs_write,
    .xTruncate = sdl_vfs_truncate,
    .xSync = sdl_vfs_sync,
    .xFileSize = sdl_vfs_file_size,
    .xLock = sdl_vfs_lock,
    .xUnlock = sdl_vfs_unlock,
    .xCheckReservedLock = sdl_vfs_check_reserved_lock,
    .xFileControl = sdl_vfs_file_control,
    .xSectorSize = sdl_vfs_sector_size,
    .xDeviceCharacteristics = sdl_vfs_device_characteristics,
};

static int sdl_vfs_open(sqlite3_vfs*, const char* name, sqlite3_file* file, int flags, int* outFlags) {
  auto* vfsFile = sdl_vfs_file(file);
  vfsFile->base.pMethods = nullptr;
  vfsFile->io = nullptr;

  if (name == nullptr || (flags & SQLITE_OPEN_READWRITE) != 0 || (flags & SQLITE_OPEN_READONLY) == 0) {
    return SQLITE_CANTOPEN;
  }

  vfsFile->io = SDL_IOFromFile(name, "rb");
  if (vfsFile->io == nullptr) {
    return SQLITE_CANTOPEN;
  }

  vfsFile->base.pMethods = &SdlVfsIoMethods;
  if (outFlags != nullptr) {
    *outFlags = SQLITE_OPEN_READONLY;
  }
  return SQLITE_OK;
}

static int sdl_vfs_delete(sqlite3_vfs*, const char*, int) { return SQLITE_READONLY; }

static int sdl_vfs_access(sqlite3_vfs*, const char* name, int flags, int* result) {
  if (result == nullptr) {
    return SQLITE_IOERR_ACCESS;
  }
  if (name == nullptr || flags == SQLITE_ACCESS_READWRITE) {
    *result = 0;
    return SQLITE_OK;
  }

  auto* io = SDL_IOFromFile(name, "rb");
  *result = io != nullptr ? 1 : 0;
  if (io != nullptr) {
    SDL_CloseIO(io);
  }
  return SQLITE_OK;
}

static int sdl_vfs_full_pathname(sqlite3_vfs*, const char* name, int outSize, char* out) {
  if (name == nullptr || out == nullptr || outSize <= 0) {
    return SQLITE_CANTOPEN;
  }
  sqlite3_snprintf(outSize, out, "%s", name);
  return SQLITE_OK;
}

static void* sdl_vfs_dl_open(sqlite3_vfs*, const char*) { return nullptr; }

static void sdl_vfs_dl_error(sqlite3_vfs*, int bytes, char* message) {
  if (message != nullptr && bytes > 0) {
    sqlite3_snprintf(bytes, message, "%s", "Dynamic loading is unsupported");
  }
}

static void (*sdl_vfs_dl_sym(sqlite3_vfs*, void*, const char*))(void) { return nullptr; }

static void sdl_vfs_dl_close(sqlite3_vfs*, void*) {}

static int sdl_vfs_randomness(sqlite3_vfs* vfs, int bytes, char* out) {
  if (auto* base = default_vfs(vfs); base != nullptr && base->xRandomness != nullptr) {
    return base->xRandomness(base, bytes, out);
  }
  if (out != nullptr && bytes > 0) {
    std::memset(out, 0, static_cast<size_t>(bytes));
  }
  return bytes;
}

static int sdl_vfs_sleep(sqlite3_vfs* vfs, int microseconds) {
  if (auto* base = default_vfs(vfs); base != nullptr && base->xSleep != nullptr) {
    return base->xSleep(base, microseconds);
  }
  return microseconds;
}

static int sdl_vfs_current_time(sqlite3_vfs* vfs, double* time) {
  if (auto* base = default_vfs(vfs); base != nullptr && base->xCurrentTime != nullptr) {
    return base->xCurrentTime(base, time);
  }
  if (time != nullptr) {
    *time = 2440587.5;
  }
  return SQLITE_OK;
}

static int sdl_vfs_get_last_error(sqlite3_vfs*, int, char*) { return SQLITE_OK; }

static bool register_sdl_vfs() {
  static std::once_flag registerOnce;
  std::call_once(registerOnce, [] {
    auto* baseVfs = sqlite3_vfs_find(nullptr);
    static sqlite3_vfs sdlVfs{
        .iVersion = 1,
        .szOsFile = static_cast<int>(sizeof(SdlVfsSqliteFile)),
        .mxPathname = 4096,
        .pNext = nullptr,
        .zName = SdlVfsName,
        .pAppData = baseVfs,
        .xOpen = sdl_vfs_open,
        .xDelete = sdl_vfs_delete,
        .xAccess = sdl_vfs_access,
        .xFullPathname = sdl_vfs_full_pathname,
        .xDlOpen = sdl_vfs_dl_open,
        .xDlError = sdl_vfs_dl_error,
        .xDlSym = sdl_vfs_dl_sym,
        .xDlClose = sdl_vfs_dl_close,
        .xRandomness = sdl_vfs_randomness,
        .xSleep = sdl_vfs_sleep,
        .xCurrentTime = sdl_vfs_current_time,
        .xGetLastError = sdl_vfs_get_last_error,
    };
    g_sdlVfsRegisterResult = sqlite3_vfs_register(&sdlVfs, 0);
  });
  return g_sdlVfsRegisterResult == SQLITE_OK;
}

#if defined(__cpp_lib_atomic_ref)
static std::atomic_ref queuedPipelines{detail::resources().stats.queuedPipelines};
static std::atomic_ref createdPipelines{detail::resources().stats.createdPipelines};
#else
struct AtomicStatRef {
  uint32_t& ref;
  uint32_t operator++() { return __atomic_add_fetch(&ref, 1, __ATOMIC_RELAXED); }
  uint32_t operator--() { return __atomic_sub_fetch(&ref, 1, __ATOMIC_RELAXED); }
  uint32_t operator++(int) { return __atomic_fetch_add(&ref, 1, __ATOMIC_RELAXED); }
  uint32_t operator--(int) { return __atomic_fetch_sub(&ref, 1, __ATOMIC_RELAXED); }
  uint32_t operator+=(uint32_t val) { return __atomic_add_fetch(&ref, val, __ATOMIC_RELAXED); }
  uint32_t operator=(uint32_t val) {
    __atomic_store_n(&ref, val, __ATOMIC_RELAXED);
    return val;
  }
};
static AtomicStatRef queuedPipelines{detail::resources().stats.queuedPipelines};
static AtomicStatRef createdPipelines{detail::resources().stats.createdPipelines};
#endif

/* melee-pc: what pipeline creation costs, logged by log_pipeline_stats.
 * Creation is Tint + vkCreateGraphicsPipelines (or the D3D12/Metal
 * equivalent); the Dawn blob cache can skip Tint and hand the driver a
 * VkPipelineCache, so the per-pipeline time is what tells a warm launch from
 * a cold one. "Needed by a draw" counts, once per pipeline, a draw that found
 * its pipeline not yet built: skipped, or on the inline path built while the
 * frame waited. That number is the stutter a player sees. */
static std::atomic_uint32_t g_statCreated{0};
static std::atomic_uint64_t g_hybridGenericDraws{0}, g_hybridSpecializedDraws{0}, g_hybridSkippedDraws{0};
static std::atomic_uint64_t g_hybridCoveredSelections{0}, g_hybridUnsupportedSelections{0};
void record_hybrid_draw(bool generic, bool ready) {
  if (!gx::hybrid_ubershaders_enabled()) return;
  if (!ready) ++g_hybridSkippedDraws;
  else if (generic) ++g_hybridGenericDraws;
  else ++g_hybridSpecializedDraws;
}

static std::atomic_uint64_t g_statCreateNs{0};
static std::atomic_uint64_t g_statCreateMaxNs{0};
static absl::flat_hash_set<PipelineRef> g_demandedPipelines; // guarded by g_pipelineMutex

static CompiledPipeline create_timed(const NewPipelineCallback& create) {
  AndroidTraceScope trace("Shader pipeline compile");
#if defined(__ANDROID__)
  // SEARCH prewarm and GX FIFO draws may compile on different threads.
  static std::mutex createMutex;
  std::unique_lock lock{createMutex};
#endif
  const auto start = std::chrono::steady_clock::now();
  auto pipeline = create();
#if defined(__ANDROID__)
  lock.unlock();
#endif
  const uint64_t ns = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
  ++g_statCreated;
  g_statCreateNs += ns;
  uint64_t max = g_statCreateMaxNs.load(std::memory_order_relaxed);
  while (ns > max && !g_statCreateMaxNs.compare_exchange_weak(max, ns, std::memory_order_relaxed)) {
  }
  return pipeline;
}

static void log_pipeline_stats() {
  size_t demanded;
  {
    std::lock_guard lock{g_pipelineMutex};
    demanded = g_demandedPipelines.size();
  }
  const uint32_t created = g_statCreated.load();
  const double totalMs = static_cast<double>(g_statCreateNs.load()) / 1e6;
  const auto dawn = webgpu::cache_stats();
  Log.info("pipelines: {} created in {:.0f} ms (avg {:.1f} ms, max {:.1f} ms), {} needed by a draw before ready; "
           "Dawn cache: {} hits ({} KiB), {} misses, {} stores ({} KiB)",
           created, totalMs, created != 0 ? totalMs / created : 0.0,
           static_cast<double>(g_statCreateMaxNs.load()) / 1e6, demanded, dawn.hits, dawn.hitBytes / 1024,
           dawn.misses, dawn.stores, dawn.storeBytes / 1024);
  if (gx::hybrid_ubershaders_enabled())
    Log.info("Hybrid shaders: {} generic draws, {} specialized draws, {} skipped draws; "
             "{} covered selections, {} unsupported selections", g_hybridGenericDraws.load(),
             g_hybridSpecializedDraws.load(), g_hybridSkippedDraws.load(),
             g_hybridCoveredSelections.load(), g_hybridUnsupportedSelections.load());
}

template <typename PipelineConfig>
static PipelineCacheWrite make_pipeline_cache_write(ShaderType type, PipelineRef hash, const PipelineConfig& config,
                                                    uint32_t firstFrameUsed) {
  static_assert(std::has_unique_object_representations_v<PipelineConfig>);

  PipelineCacheWrite write{
      .type = type,
      .hash = hash,
      .configVersion = config.version,
      .config = ByteBuffer(sizeof(config)),
      .firstFrameUsed = firstFrameUsed,
  };
  std::memcpy(write.config.data(), &config, sizeof(config));
  return write;
}

static void enqueue_pipeline_cache_write(PipelineCacheWrite write) {
  if (g_pipelineCacheBroken || g_pipelineCacheDb == nullptr) {
    return;
  }

  {
    std::lock_guard lock{g_pipelineCacheWriterMutex};
    g_pipelineCacheWriteQueue.emplace_back(std::move(write));
  }
  g_pipelineCacheWriterCv.notify_one();
}

/* Runs on whichever thread built the pipeline, sometimes under g_pipelineMutex
 * (inline builds), hence its own mutex. Aurora aborts on a pipeline the driver
 * rejects (immediate error handling), so reaching here means it was accepted. */
static void mark_device_built(ShaderType type, HashType cacheKey) {
  if constexpr (!DeviceBuiltRowsOnly) {
    return;
  }
  {
    std::lock_guard lock{g_deviceBuiltMutex};
    if (!g_deviceBuilt.insert(cacheKey).second) {
      return;
    }
  }
  enqueue_pipeline_cache_write(PipelineCacheWrite{.type = type, .hash = cacheKey, .deviceBuilt = true});
}

template <typename Queue>
static auto find_pending_pipeline(Queue& queue, PipelineRef hash) {
  return std::find_if(queue.begin(), queue.end(), [=](const PendingPipeline& pending) { return pending.hash == hash; });
}

enum class PipelinePriority {
  Background, // cache warmup
  Normal,     // async skip draw
  Blocking,   // block until compiled
};

static void promote_pending_pipeline(PipelineRef hash, PipelinePriority priority) {
  if (priority == PipelinePriority::Background) {
    return;
  }

  auto backgroundIt = find_pending_pipeline(g_backgroundPipelineQueue, hash);
  if (backgroundIt == g_backgroundPipelineQueue.end()) {
    return;
  }
  if (priority == PipelinePriority::Blocking) {
    g_pipelineQueue.emplace_front(std::move(*backgroundIt));
  } else {
    g_pipelineQueue.emplace_back(std::move(*backgroundIt));
  }
  g_backgroundPipelineQueue.erase(backgroundIt);
}

static std::optional<PendingPipeline> take_pending_pipeline(PipelineRef hash) {
  auto priorityIt = find_pending_pipeline(g_pipelineQueue, hash);
  if (priorityIt != g_pipelineQueue.end()) {
    PendingPipeline pending = std::move(*priorityIt);
    g_pipelineQueue.erase(priorityIt);
    g_pendingPipelines.erase(hash);
    return pending;
  }

  auto backgroundIt = find_pending_pipeline(g_backgroundPipelineQueue, hash);
  if (backgroundIt != g_backgroundPipelineQueue.end()) {
    PendingPipeline pending = std::move(*backgroundIt);
    g_backgroundPipelineQueue.erase(backgroundIt);
    g_pendingPipelines.erase(hash);
    return pending;
  }

  return std::nullopt;
}

static void notify_pipeline_ready(bool queued, uint32_t pipelineCount) {
  createdPipelines += pipelineCount;
  if (queued && --queuedPipelines == 0 && g_gpuCachePrunePending.exchange(false, std::memory_order_acq_rel)) {
    // Prune GPU cache entries after fully loading the pipeline cache.
    webgpu::cache_prune();
  }
  g_pipelineReadyCv.notify_all();
}

template <typename Config>
static void remember_pipeline_config(ShaderType type, const Config& config, uint32_t firstFrameUsed, bool persist) {
  const auto cacheKey = xxh3_hash(config, static_cast<HashType>(type));
  bool changed = false;
  uint64_t newScene = 0;
  {
    std::lock_guard lock{g_pipelineMutex};
    auto [it, inserted] = g_knownPipelines.try_emplace(cacheKey, KnownPipeline{type, config, firstFrameUsed});
    changed = inserted || firstFrameUsed < it->second.firstFrameUsed;
    it->second.firstFrameUsed = std::min(it->second.firstFrameUsed, firstFrameUsed);
    if (type == ShaderType::GX && g_pipelineScene != 0 &&
        g_scenePipelines[g_pipelineScene].insert(cacheKey).second) newScene = g_pipelineScene;
  }
  if (persist && changed) {
    enqueue_pipeline_cache_write(make_pipeline_cache_write(type, cacheKey, config, firstFrameUsed));
  }
  if (persist && newScene != 0)
    enqueue_pipeline_cache_write(PipelineCacheWrite{.type = type, .hash = cacheKey, .scene = newScene});
}

static PipelineRef find_pipeline_impl(PipelineRef runtimeKey, NewPipelineCallback&& cb,
                                      PipelinePriority priority = PipelinePriority::Normal) {
  ZoneScoped;

  const bool blocking = priority == PipelinePriority::Blocking;
  bool notifyWorker = false;
  bool pipelineReady = false;
  bool createdPipeline = false;
  uint32_t pipelineCount = 0;
  bool queued = false;
  {
    std::scoped_lock guard{g_pipelineMutex};
    auto pipelineIt = g_pipelines.find(runtimeKey);
    if (pipelineIt == g_pipelines.end() && priority != PipelinePriority::Background) {
      g_demandedPipelines.insert(runtimeKey);
    }
    if (pipelineIt != g_pipelines.end()) {
      pipelineReady = true;
    } else if (g_pendingPipelines.contains(runtimeKey)) {
      // Cached draws need the same inline budget as newly discovered pipelines.
      if (!g_hasPipelineThread && (blocking || (priority == PipelinePriority::Normal &&
                                               g_pipelinesPerFrame < BuildPipelinesPerFrame))) {
        auto pending = take_pending_pipeline(runtimeKey);
        if (pending) {
          auto result = create_timed(pending->create);
          pipelineCount = result.pipeline_count();
          g_pipelines.try_emplace(runtimeKey, std::move(result));
          pipelineReady = true;
          g_pipelinesPerFrame += std::max(1u, pipelineCount);
          createdPipeline = true;
          queued = true;
        }
      } else {
        promote_pending_pipeline(runtimeKey, priority);
        notifyWorker = priority != PipelinePriority::Background;
      }
    } else if (!g_hasPipelineThread && priority != PipelinePriority::Background &&
               (blocking || g_pipelinesPerFrame < BuildPipelinesPerFrame)) {
      auto result = create_timed(cb);
      pipelineCount = result.pipeline_count();
      g_pipelines.try_emplace(runtimeKey, std::move(result));
      pipelineReady = true;
      g_pipelinesPerFrame += std::max(1u, pipelineCount);
      createdPipeline = true;
    } else {
      PendingPipeline pending{
          .hash = runtimeKey,
          .create = std::move(cb),
      };
      switch (priority) {
      case PipelinePriority::Background:
        g_backgroundPipelineQueue.emplace_back(std::move(pending));
        break;
      case PipelinePriority::Normal:
        g_pipelineQueue.emplace_back(std::move(pending));
        break;
      case PipelinePriority::Blocking:
        g_pipelineQueue.emplace_front(std::move(pending));
        break;
      }
      g_pendingPipelines.insert(runtimeKey);
      ++queuedPipelines;
      notifyWorker = true;
    }
  }

  if (createdPipeline) {
    notify_pipeline_ready(queued, pipelineCount);
  }

  if (notifyWorker) {
    g_pipelineQueueCv.notify_one();
  }

  if (blocking && !pipelineReady) {
    std::unique_lock lock{g_pipelineMutex};
    g_pipelineReadyCv.wait(lock, [=] { return g_pipelines.contains(runtimeKey) || g_pipelineThreadEnd; });
  }
  return runtimeKey;
}

#ifdef __ANDROID__
static CompiledPipeline checked_android_pipeline(const NewPipelineCallback& create) {
  // create_timed serializes Android calls, including the device's error-scope stack.
  for (auto filter : {wgpu::ErrorFilter::Validation, wgpu::ErrorFilter::Internal, wgpu::ErrorFilter::OutOfMemory})
    webgpu::g_device.PushErrorScope(filter);
  auto pipeline = create();
  auto accepted = std::make_shared<bool>(true);
  for (int i = 0; i < 3; ++i) {
    const auto future = webgpu::g_device.PopErrorScope(wgpu::CallbackMode::WaitAnyOnly,
        [accepted](wgpu::PopErrorScopeStatus status, wgpu::ErrorType type, wgpu::StringView message) {
          if (status != wgpu::PopErrorScopeStatus::Success || type != wgpu::ErrorType::NoError) {
            *accepted = false;
            Log.warn("Android pipeline rejected: {}", message);
          }
        });
    if (webgpu::g_instance.WaitAny(future, 5000000000) != wgpu::WaitStatus::Success) {
      *accepted = false;
      Log.warn("Android pipeline error check did not complete");
    }
  }
  return *accepted ? pipeline : CompiledPipeline{};
}
#endif

static PipelineRef resolve_pipeline(ShaderType type, const gx::PipelineConfig& config, const RenderTargetLayout& layout,
                                    PipelinePriority priority) {
  const auto cacheKey = xxh3_hash(config, static_cast<HashType>(type));
  return find_pipeline_impl(
      xxh3_hash(layout.key, cacheKey),
      [type, cacheKey, config, layout] {
#ifdef __ANDROID__
        auto pipeline = checked_android_pipeline([&] { return create_pipeline(config, layout); });
#else
        auto pipeline = create_pipeline(config, layout);
#endif
        if (pipeline.main) mark_device_built(type, cacheKey);
        return pipeline;
      },
      priority);
}

static PipelineRef resolve_pipeline(ShaderType type, const clear::PipelineConfig& config,
                                    const RenderTargetLayout& layout, PipelinePriority priority) {
  const auto cacheKey = xxh3_hash(config, static_cast<HashType>(type));
  return find_pipeline_impl(
      xxh3_hash(layout.key, cacheKey),
      [type, cacheKey, config, layout] {
        auto pipeline = CompiledPipeline{.main = create_pipeline(config, layout)};
        mark_device_built(type, cacheKey);
        return pipeline;
      },
      priority);
}

#ifdef AURORA_ENABLE_RMLUI
static PipelineRef resolve_pipeline(ShaderType type, const rmlui::PipelineConfig& config, const RenderTargetLayout&,
                                    PipelinePriority priority) {
  const auto cacheKey = xxh3_hash(config, static_cast<HashType>(type));
  return find_pipeline_impl(
      cacheKey,
      [type, cacheKey, config] {
        auto pipeline = CompiledPipeline{.main = rmlui::create_pipeline(config)};
        mark_device_built(type, cacheKey);
        return pipeline;
      },
      priority);
}
#endif

static void pipeline_cache_abort() {
  g_pipelineCacheBroken = true;
  if (g_pipelineSceneStmt != nullptr) {
    sqlite3_finalize(g_pipelineSceneStmt);
    g_pipelineSceneStmt = nullptr;
  }
  if (g_pipelineCacheLoadStmt != nullptr) {
    sqlite3_finalize(g_pipelineCacheLoadStmt);
    g_pipelineCacheLoadStmt = nullptr;
  }
  if (g_pipelineCacheUpsertStmt != nullptr) {
    sqlite3_finalize(g_pipelineCacheUpsertStmt);
    g_pipelineCacheUpsertStmt = nullptr;
  }
  if (g_pipelineDeviceStmt != nullptr) {
    sqlite3_finalize(g_pipelineDeviceStmt);
    g_pipelineDeviceStmt = nullptr;
  }
  if (g_pipelineCacheDb != nullptr) {
    sqlite3_close(g_pipelineCacheDb);
    g_pipelineCacheDb = nullptr;
  }
}

static bool write_pipeline_cache_record(const PipelineCacheWrite& write);

static std::string pipeline_cache_seed_path() {
  if (g_config.resourcesPath == nullptr || g_config.resourcesPath[0] == '\0') {
    return InitialPipelineCacheName;
  }

  std::string path{g_config.resourcesPath};
  if (path.back() != '/' && path.back() != '\\') {
    path += '/';
  }
  path += InitialPipelineCacheName;
  return path;
}

/* The seed has always been packaged beside the executable, which is the
 * directory aurora used before resourcesPath became configurable. A host that
 * points resourcesPath at a directory holding no seed -- melee-pc does, for
 * the launcher's own assets -- would otherwise find nothing and compile every
 * pipeline on first use, which players hit as a multi-second stutter. */
static std::string pipeline_cache_seed_beside_exe_path() {
  const char* base = SDL_GetBasePath();
  if (base == nullptr) {
    return InitialPipelineCacheName;
  }
  std::string path{base};
  if (path.empty() || (path.back() != '/' && path.back() != '\\')) {
    path += '/';
  }
  path += InitialPipelineCacheName;
  return path;
}

static sqlite3* open_pipeline_cache_seed_db(const std::string& path) {
  if (!register_sdl_vfs()) {
    Log.warn("Failed to register SDL pipeline cache seed VFS");
    return nullptr;
  }

  sqlite3* seedDb = nullptr;
  const auto ret = sqlite3_open_v2(path.c_str(), &seedDb, SQLITE_OPEN_READONLY | SQLITE_OPEN_PRIVATECACHE, SdlVfsName);
  if (ret != SQLITE_OK) {
    if (seedDb != nullptr) {
      sqlite3_close(seedDb);
    }
    return nullptr; /* the caller names every path it tried */
  }

  bool schemaMatch = false;
  const auto schemaQuery = fmt::format("SELECT 1 FROM aurora_schema WHERE value = {}", PipelineCacheSchema);
  const auto schemaRet =
      sqlite::exec(seedDb, schemaQuery.c_str(), [&schemaMatch](int, char**, char**) { schemaMatch = true; });
  if (schemaRet != SQLITE_OK) {
    Log.warn("Failed to read bundled pipeline cache schema from '{}': {}", path, sqlite3_errmsg(seedDb));
    sqlite3_close(seedDb);
    return nullptr;
  }
  if (!schemaMatch) {
    Log.warn("Bundled pipeline cache '{}' does not use schema version {}", path, PipelineCacheSchema);
    sqlite3_close(seedDb);
    return nullptr;
  }

  return seedDb;
}

static bool portable_starter_config(const uint8_t* bytes, int size) {
  if (!bytes || size != sizeof(gx::PipelineConfig)) return false;
  gx::PipelineConfig config;
  std::memcpy(&config, bytes, sizeof(config));
  return config.version == gx::GXPipelineConfigVersion;
}

static void seed_pipeline_cache() {
  if (g_pipelineCacheBroken || g_pipelineCacheDb == nullptr || g_pipelineCacheUpsertStmt == nullptr) {
    return;
  }

  // If the target database is already populated, skip re-seeding to accelerate startup
  bool alreadySeeded = false;
  sqlite::exec(g_pipelineCacheDb, "SELECT 1 FROM pipeline_cache LIMIT 1;",
               [&alreadySeeded](int, char**, char**) { alreadySeeded = true; });
  if (alreadySeeded && !DeviceBuiltRowsOnly) {
    return;
  }

  const auto seedPath = pipeline_cache_seed_path();
  const auto besideExe = pipeline_cache_seed_beside_exe_path();
  std::string usedPath = seedPath;
  sqlite3* seedDb = open_pipeline_cache_seed_db(seedPath);
  if (seedDb == nullptr && besideExe != seedPath) {
    seedDb = open_pipeline_cache_seed_db(besideExe);
    usedPath = besideExe;
  }
  if (seedDb == nullptr) {
    Log.info("No bundled initial pipeline cache found at '{}' or '{}'", seedPath, besideExe);
    return;
  }

  sqlite3_stmt* seedStmt = nullptr;
  sqlite3_stmt* starterStmt = nullptr;
  auto closeSeed = [&] {
    if (seedStmt != nullptr) {
      sqlite3_finalize(seedStmt);
      seedStmt = nullptr;
    }
    sqlite3_finalize(starterStmt);
    sqlite3_close(seedDb);
  };

  if constexpr (DeviceBuiltRowsOnly) {
    bool portable = false;
    sqlite::exec(seedDb, "SELECT value FROM melee_portable_starter WHERE value = 1;",
                 [&](int, char**, char**) { portable = true; });
    if (!portable || sqlite3_prepare_v2(g_pipelineCacheDb,
        "INSERT OR IGNORE INTO pipeline_starter(type, hash) VALUES (?, ?)", -1, &starterStmt, nullptr) != SQLITE_OK) {
      Log.warn("Ignoring unrecognized Android starter shader inventory");
      closeSeed();
      return;
    }
  }

  auto ret = sqlite3_prepare_v3(seedDb,
                                "SELECT type, hash, config_version, config_size, config, first_frame_used "
                                "FROM pipeline_cache",
                                -1, 0, &seedStmt, nullptr);
  if (ret != SQLITE_OK) {
    Log.warn("Failed to read bundled pipeline cache rows from '{}': {}", usedPath, sqlite3_errmsg(seedDb));
    closeSeed();
    return;
  }

  bool writeFailed = false;
  bool readFailed = false;
  uint32_t mergedRows = 0;
  uint32_t skippedRows = 0;
  {
    sqlite::Transaction tx(g_pipelineCacheDb, Log, true);
    if (!tx) {
      Log.error("Failed to begin pipeline cache seed transaction");
      closeSeed();
      pipeline_cache_abort();
      return;
    }

    while ((ret = sqlite3_step(seedStmt)) == SQLITE_ROW) {
      const auto typeValue = sqlite3_column_int(seedStmt, 0);
      const auto hashValue = sqlite3_column_int64(seedStmt, 1);
      const auto configVersionValue = sqlite3_column_int(seedStmt, 2);
      const auto configSizeValue = sqlite3_column_int(seedStmt, 3);
      const auto* configBlob = static_cast<const uint8_t*>(sqlite3_column_blob(seedStmt, 4));
      const auto configBlobSize = sqlite3_column_bytes(seedStmt, 4);
      const auto firstFrameUsedValue = sqlite3_column_int64(seedStmt, 5);
      constexpr auto MaxShaderTypeValue = std::numeric_limits<std::underlying_type_t<ShaderType>>::max();
      if (typeValue < 0 || typeValue > MaxShaderTypeValue || configVersionValue < 0 || configSizeValue < 0 ||
          configSizeValue != configBlobSize || (configBlobSize > 0 && configBlob == nullptr) ||
          firstFrameUsedValue < 0 || firstFrameUsedValue > std::numeric_limits<uint32_t>::max()) {
        ++skippedRows;
        continue;
      }

      if constexpr (DeviceBuiltRowsOnly) {
        if (typeValue != underlying(ShaderType::GX) || !portable_starter_config(configBlob, configBlobSize)) {
          ++skippedRows;
          continue;
        }
      }

      PipelineCacheWrite write{
          .type = static_cast<ShaderType>(typeValue),
          .hash = static_cast<PipelineRef>(hashValue),
          .configVersion = static_cast<uint32_t>(configVersionValue),
          .config = ByteBuffer(static_cast<size_t>(configBlobSize)),
          .firstFrameUsed = static_cast<uint32_t>(firstFrameUsedValue),
      };
      if (configBlobSize > 0) {
        std::memcpy(write.config.data(), configBlob, static_cast<size_t>(configBlobSize));
      }

      if (!write_pipeline_cache_record(write)) {
        writeFailed = true;
        break;
      }
      if (starterStmt) {
        sqlite3_bind_int(starterStmt, 1, typeValue);
        sqlite3_bind_int64(starterStmt, 2, hashValue);
        const bool allowed = sqlite3_step(starterStmt) == SQLITE_DONE;
        sqlite3_reset(starterStmt);
        sqlite3_clear_bindings(starterStmt);
        if (!allowed) { writeFailed = true; break; }
      }
      ++mergedRows;
    }

    if (!writeFailed && ret != SQLITE_DONE) {
      Log.warn("Failed while reading bundled pipeline cache rows from '{}': {}", usedPath, sqlite3_errmsg(seedDb));
      readFailed = true;
    }

    if (!writeFailed && !readFailed) {
      tx.commit();
    }
  }

  closeSeed();

  if (writeFailed) {
    pipeline_cache_abort();
    return;
  }

  if (!readFailed) {
    Log.info("Seeded pipeline cache from '{}' ({} rows merged, {} rows skipped)", usedPath, mergedRows, skippedRows);
  }
}

static bool prepare_pipeline_cache_db() {
  if (g_pipelineCacheBroken) {
    return false;
  }
  if (g_pipelineCacheDb != nullptr) {
    return true;
  }

  const auto path = io::fs_path_to_string(io::fs_path_from_string(g_config.cachePath) / "pipeline_cache.db");
  auto ret = sqlite3_open(path.c_str(), &g_pipelineCacheDb);
  if (ret != SQLITE_OK) {
    Log.error("Failed to open pipeline cache database: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return false;
  }

#ifdef __EMSCRIPTEN__
  // MEMFS has no shared memory for the WAL index and the page is torn down
  // without a checkpoint, so WAL commits never reached the persisted database.
  ret = sqlite::exec(g_pipelineCacheDb, "PRAGMA journal_mode=MEMORY; PRAGMA synchronous=OFF;");
#else
  ret = sqlite::exec(g_pipelineCacheDb, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
#endif
  if (ret != SQLITE_OK) {
    Log.error("Failed to set pipeline cache pragmas: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return false;
  }

  bool schemaFailed = false;
  {
    sqlite::Transaction tx(g_pipelineCacheDb, Log, true);
    if (!tx) {
      Log.error("Failed to begin pipeline cache schema transaction");
      schemaFailed = true;
    } else {
      ret = sqlite::exec(g_pipelineCacheDb, "CREATE TABLE IF NOT EXISTS aurora_schema(value INTEGER);");
      if (ret != SQLITE_OK) {
        Log.error("Failed to create pipeline cache schema table: {}", sqlite3_errmsg(g_pipelineCacheDb));
        schemaFailed = true;
      }
    }

    bool schemaMatch = false;
    if (!schemaFailed) {
      const auto schemaQuery = fmt::format("SELECT 1 FROM aurora_schema WHERE value = {}", PipelineCacheSchema);
      ret = sqlite::exec(g_pipelineCacheDb, schemaQuery.c_str(),
                         [&schemaMatch](int, char**, char**) { schemaMatch = true; });
      if (ret != SQLITE_OK) {
        Log.error("Failed to read pipeline cache schema version: {}", sqlite3_errmsg(g_pipelineCacheDb));
        schemaFailed = true;
      }
    }

    if (!schemaFailed && !schemaMatch) {
      const auto schemaSql = fmt::format(
          R"(DROP TABLE IF EXISTS pipeline_scene;
DROP TABLE IF EXISTS pipeline_cache;
CREATE TABLE pipeline_cache (
  type INTEGER NOT NULL,
  hash INTEGER NOT NULL,
  config_version INTEGER NOT NULL,
  config_size INTEGER NOT NULL,
  config BLOB NOT NULL,
  first_frame_used INTEGER NOT NULL,
  PRIMARY KEY (type, hash)
);
CREATE INDEX pipeline_cache_load_order_idx
  ON pipeline_cache(type, config_version, first_frame_used);
DELETE FROM aurora_schema;
INSERT INTO aurora_schema VALUES ({});)",
          PipelineCacheSchema);
      ret = sqlite::exec(g_pipelineCacheDb, schemaSql.c_str());
      if (ret != SQLITE_OK) {
        Log.error("Failed to initialize pipeline cache schema: {}", sqlite3_errmsg(g_pipelineCacheDb));
        schemaFailed = true;
      }
    }

    if (!schemaFailed) {
      tx.commit();
    }
  }

  if (schemaFailed) {
    pipeline_cache_abort();
    return false;
  }

  ret = sqlite::exec(g_pipelineCacheDb,
      "CREATE TABLE IF NOT EXISTS pipeline_scene (scene INTEGER NOT NULL, hash INTEGER NOT NULL, "
      "PRIMARY KEY (scene, hash)) WITHOUT ROWID;");
  if (ret == SQLITE_OK)
    ret = sqlite3_prepare_v3(g_pipelineCacheDb,
        "INSERT OR IGNORE INTO pipeline_scene (scene, hash) VALUES (?, ?)",
        -1, SQLITE_PREPARE_PERSISTENT, &g_pipelineSceneStmt, nullptr);
  if (ret != SQLITE_OK) {
    Log.error("Failed to prepare pipeline scene history: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return false;
  }

  ret = sqlite3_prepare_v3(g_pipelineCacheDb,
                           "SELECT config, first_frame_used FROM pipeline_cache "
                           "WHERE type = ? AND config_version = ? "
                           "ORDER BY first_frame_used ASC, rowid ASC",
                           -1, SQLITE_PREPARE_PERSISTENT, &g_pipelineCacheLoadStmt, nullptr);
  if (ret != SQLITE_OK) {
    Log.error("Failed to prepare pipeline cache load statement: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return false;
  }

  ret = sqlite3_prepare_v3(
      g_pipelineCacheDb,
      "INSERT INTO pipeline_cache (type, hash, config_version, config_size, config, first_frame_used) "
      "VALUES (?, ?, ?, ?, ?, ?) "
      "ON CONFLICT(type, hash) DO UPDATE SET "
      "config_version = excluded.config_version, "
      "config_size = excluded.config_size, "
      "config = excluded.config, "
      "first_frame_used = MIN(pipeline_cache.first_frame_used, excluded.first_frame_used)",
      -1, SQLITE_PREPARE_PERSISTENT, &g_pipelineCacheUpsertStmt, nullptr);
  if (ret != SQLITE_OK) {
    Log.error("Failed to prepare pipeline cache upsert statement: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return false;
  }

  if constexpr (DeviceBuiltRowsOnly) {
    ret = sqlite::exec(g_pipelineCacheDb,
                       "CREATE TABLE IF NOT EXISTS pipeline_device ("
                       "type INTEGER NOT NULL, hash INTEGER NOT NULL, PRIMARY KEY (type, hash)"
                       ") WITHOUT ROWID;"
                       "CREATE TEMP TABLE IF NOT EXISTS pipeline_starter ("
                       "type INTEGER NOT NULL, hash INTEGER NOT NULL, PRIMARY KEY (type, hash)"
                       ") WITHOUT ROWID;");
    if (ret == SQLITE_OK) {
      ret = sqlite3_prepare_v3(g_pipelineCacheDb, "INSERT OR IGNORE INTO pipeline_device (type, hash) VALUES (?, ?)",
                               -1, SQLITE_PREPARE_PERSISTENT, &g_pipelineDeviceStmt, nullptr);
    }
    if (ret != SQLITE_OK) {
      Log.error("Failed to prepare pipeline_device table: {}", sqlite3_errmsg(g_pipelineCacheDb));
      pipeline_cache_abort();
      return false;
    }
  }

  seed_pipeline_cache();
  if (g_pipelineCacheBroken) {
    return false;
  }

  return true;
}

static void prune_old_pipeline_cache_versions() {
  if (!prepare_pipeline_cache_db()) {
    return;
  }

  const auto clearDelete = fmt::format("DELETE FROM pipeline_cache WHERE type = {} AND config_version < {}",
                                       underlying(ShaderType::Clear), clear::ClearPipelineConfigVersion);
  auto ret = sqlite::exec(g_pipelineCacheDb, clearDelete.c_str());
  if (ret != SQLITE_OK) {
    Log.error("Failed to prune clear pipeline cache rows: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return;
  }

  const auto gxDelete = fmt::format("DELETE FROM pipeline_cache WHERE type = {} AND config_version < {}",
                                    underlying(ShaderType::GX), gx::GXPipelineConfigVersion);
  ret = sqlite::exec(g_pipelineCacheDb, gxDelete.c_str());
  if (ret != SQLITE_OK) {
    Log.error("Failed to prune GX pipeline cache rows: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return;
  }

#ifdef AURORA_ENABLE_RMLUI
  const auto rmlDelete = fmt::format("DELETE FROM pipeline_cache WHERE type = {} AND config_version < {}",
                                     underlying(ShaderType::Rml), rmlui::RmlPipelineConfigVersion);
  ret = sqlite::exec(g_pipelineCacheDb, rmlDelete.c_str());
  if (ret != SQLITE_OK) {
    Log.error("Failed to prune RmlUi pipeline cache rows: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return;
  }
#endif

  if constexpr (DeviceBuiltRowsOnly) {
    // Discard obsolete marks and unbuilt rows outside the starter inventory.
    ret = sqlite::exec(g_pipelineCacheDb,
                       "DELETE FROM pipeline_device WHERE NOT EXISTS (SELECT 1 FROM pipeline_cache c "
                       "WHERE c.type = pipeline_device.type AND c.hash = pipeline_device.hash);"
                       "DELETE FROM pipeline_cache WHERE NOT EXISTS (SELECT 1 FROM pipeline_device d "
                       "WHERE d.type = pipeline_cache.type AND d.hash = pipeline_cache.hash) "
                       "AND NOT EXISTS (SELECT 1 FROM pipeline_starter s "
                       "WHERE s.type = pipeline_cache.type AND s.hash = pipeline_cache.hash);");
    if (ret != SQLITE_OK) {
      Log.error("Failed to prune pipeline rows this device has not built: {}", sqlite3_errmsg(g_pipelineCacheDb));
      pipeline_cache_abort();
      return;
    }
    if (const auto dropped = sqlite3_changes(g_pipelineCacheDb); dropped > 0) {
      Log.info("Dropped {} pipeline cache rows this device has not built", dropped);
    }
  }
}

static bool write_pipeline_cache_record(const PipelineCacheWrite& write) {
  const auto fail = [&]() {
    sqlite3_reset(g_pipelineCacheUpsertStmt);
    sqlite3_clear_bindings(g_pipelineCacheUpsertStmt);
    return false;
  };

  auto ret = sqlite3_bind_int(g_pipelineCacheUpsertStmt, 1, underlying(write.type));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache type: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }
  ret = sqlite3_bind_int64(g_pipelineCacheUpsertStmt, 2, static_cast<sqlite3_int64>(write.hash));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache hash: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }
  ret = sqlite3_bind_int(g_pipelineCacheUpsertStmt, 3, static_cast<int>(write.configVersion));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache config version: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }
  ret = sqlite3_bind_int(g_pipelineCacheUpsertStmt, 4, static_cast<int>(write.config.size()));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache config size: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }
  ret = sqlite3_bind_blob64(g_pipelineCacheUpsertStmt, 5, write.config.data(), write.config.size(), SQLITE_TRANSIENT);
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache config blob: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }
  ret = sqlite3_bind_int64(g_pipelineCacheUpsertStmt, 6, static_cast<sqlite3_int64>(write.firstFrameUsed));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache first-frame-used: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }

  ret = sqlite3_step(g_pipelineCacheUpsertStmt);
  if (ret != SQLITE_DONE) {
    Log.error("Failed to upsert pipeline cache row: {}", sqlite3_errmsg(g_pipelineCacheDb));
    return fail();
  }

  sqlite3_reset(g_pipelineCacheUpsertStmt);
  sqlite3_clear_bindings(g_pipelineCacheUpsertStmt);
  return true;
}

static bool write_device_built_record(const PipelineCacheWrite& write) {
  int ret = sqlite3_bind_int(g_pipelineDeviceStmt, 1, underlying(write.type));
  if (ret == SQLITE_OK) {
    ret = sqlite3_bind_int64(g_pipelineDeviceStmt, 2, static_cast<sqlite3_int64>(write.hash));
  }
  if (ret == SQLITE_OK) {
    ret = sqlite3_step(g_pipelineDeviceStmt) == SQLITE_DONE ? SQLITE_OK : SQLITE_ERROR;
  }
  if (ret != SQLITE_OK) {
    Log.error("Failed to mark pipeline as built on this device: {}", sqlite3_errmsg(g_pipelineCacheDb));
  }
  sqlite3_reset(g_pipelineDeviceStmt);
  sqlite3_clear_bindings(g_pipelineDeviceStmt);
  return ret == SQLITE_OK;
}

static bool write_scene_record(const PipelineCacheWrite& write) {
  int ret = sqlite3_bind_int64(g_pipelineSceneStmt, 1, static_cast<sqlite3_int64>(write.scene));
  if (ret == SQLITE_OK)
    ret = sqlite3_bind_int64(g_pipelineSceneStmt, 2, static_cast<sqlite3_int64>(write.hash));
  if (ret == SQLITE_OK)
    ret = sqlite3_step(g_pipelineSceneStmt) == SQLITE_DONE ? SQLITE_OK : SQLITE_ERROR;
  if (ret != SQLITE_OK)
    Log.error("Failed to save pipeline scene history: {}", sqlite3_errmsg(g_pipelineCacheDb));
  sqlite3_reset(g_pipelineSceneStmt);
  sqlite3_clear_bindings(g_pipelineSceneStmt);
  return ret == SQLITE_OK;
}

static void pipeline_cache_writer() {
#ifdef TRACY_ENABLE
  tracy::SetThreadName("Pipeline cache writer thread");
#endif

  while (true) {
    std::deque<PipelineCacheWrite> batch;
    {
      std::unique_lock lock{g_pipelineCacheWriterMutex};
      g_pipelineCacheWriterCv.wait(lock,
                                   [] { return g_pipelineCacheWriterStop || !g_pipelineCacheWriteQueue.empty(); });
      if (g_pipelineCacheWriterStop && g_pipelineCacheWriteQueue.empty()) {
        return;
      }
      batch.swap(g_pipelineCacheWriteQueue);
    }

    bool writeFailed = false;
    {
      sqlite::Transaction tx(g_pipelineCacheDb, Log, true);
      if (!tx) {
        Log.error("Failed to begin pipeline cache write transaction");
        writeFailed = true;
      } else {
        for (const auto& write : batch) {
          if (!(write.scene ? write_scene_record(write) :
                write.deviceBuilt ? write_device_built_record(write) : write_pipeline_cache_record(write))) {
            writeFailed = true;
            break;
          }
        }

        if (!writeFailed) {
          tx.commit();
        }
      }
    }

    if (writeFailed) {
      pipeline_cache_abort();
      return;
    }
  }
}

static void build_pending_pipeline(PendingPipeline& pending) {
  auto result = create_timed(pending.create);
  const auto pipelineCount = result.pipeline_count();
  {
    std::lock_guard lock{g_pipelineMutex};
    g_pipelines.try_emplace(pending.hash, std::move(result));
    g_pendingPipelines.erase(pending.hash);
  }
  notify_pipeline_ready(true, pipelineCount);
}

static void pipeline_worker() {
#ifdef TRACY_ENABLE
  tracy::SetThreadName("Pipeline compilation thread");
#endif
  if (g_hasPipelineThread && !g_pipelineSync) {
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
  }

  while (g_hasPipelineThread || g_pipelinesPerFrame < BuildPipelinesPerFrame) {
    PendingPipeline pending;
    {
      std::unique_lock lock{g_pipelineMutex};
      if (g_hasPipelineThread) {
        // Several workers share the queues, so always re-check under the lock
        // rather than trusting a "has more" observed before it was released.
        g_pipelineQueueCv.wait(
            lock, [] { return !g_pipelineQueue.empty() || !g_backgroundPipelineQueue.empty() || g_pipelineThreadEnd; });
      } else if (g_pipelineQueue.empty()) {
        // On platforms without a background compilation thread (Android, WebGPU),
        // only process pipelines actively queued by the current frame (g_pipelineQueue).
        // Never stall the presentation loop compiling background pipelines; those
        // are built by wait_pipelines when the host has time to spare (the launcher).
        return;
      }
      if (g_pipelineThreadEnd) {
        break;
      }
      auto& source = (!g_hasPipelineThread || !g_pipelineQueue.empty()) ? g_pipelineQueue : g_backgroundPipelineQueue;
      pending = std::move(source.front());
      source.pop_front();
    }
auto result = create_timed(pending.create);
    const auto pipelineCount = result.pipeline_count();
    {
      std::lock_guard lock{g_pipelineMutex};
      g_pipelines.try_emplace(pending.hash, std::move(result));
      g_pendingPipelines.erase(pending.hash);
    }
    if (!g_hasPipelineThread) {
      g_pipelinesPerFrame += std::max(1u, pipelineCount);
    }
notify_pipeline_ready(true, pipelineCount);
  }
}

template <typename PipelineConfig>
static size_t load_pipeline_cache_entries(ShaderType type, uint32_t configVersion) {
  if (!prepare_pipeline_cache_db()) {
    return 0;
  }

  auto ret = sqlite3_bind_int(g_pipelineCacheLoadStmt, 1, underlying(type));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache load type: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return 0;
  }
  ret = sqlite3_bind_int(g_pipelineCacheLoadStmt, 2, static_cast<int>(configVersion));
  if (ret != SQLITE_OK) {
    Log.error("Failed to bind pipeline cache load config version: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
    return 0;
  }

  size_t acceptedRows = 0;
  while ((ret = sqlite3_step(g_pipelineCacheLoadStmt)) == SQLITE_ROW) {
    const auto* configBlob = static_cast<const uint8_t*>(sqlite3_column_blob(g_pipelineCacheLoadStmt, 0));
    const auto configSize = sqlite3_column_bytes(g_pipelineCacheLoadStmt, 0);
    const auto firstFrameUsed = static_cast<uint32_t>(sqlite3_column_int64(g_pipelineCacheLoadStmt, 1));
    if (configSize != static_cast<int>(sizeof(PipelineConfig)) || (configSize != 0 && configBlob == nullptr)) {
      continue;
    }

    PipelineConfig config;
    std::memcpy(&config, configBlob, sizeof(config));
    if (config.version != configVersion) {
      continue;
    }

    if constexpr (std::is_same_v<PipelineConfig, gx::PipelineConfig>) {
      if (config.shaderConfig.uberTev && !gx::hybrid_ubershaders_enabled()) continue;
    }
    remember_pipeline_config(type, config, firstFrameUsed, false);
    ++acceptedRows;
  }

  if (ret != SQLITE_DONE) {
    Log.error("Failed to read pipeline cache rows: {}", sqlite3_errmsg(g_pipelineCacheDb));
    pipeline_cache_abort();
  }

  sqlite3_reset(g_pipelineCacheLoadStmt);
  sqlite3_clear_bindings(g_pipelineCacheLoadStmt);
  return acceptedRows;
}

static size_t load_pipeline_cache() {
  if (!prepare_pipeline_cache_db()) {
    return 0;
  }
  prune_old_pipeline_cache_versions();
  if (g_pipelineCacheBroken) {
    return 0;
  }

  size_t acceptedRows = 0;
#ifdef AURORA_ENABLE_RMLUI
  acceptedRows += load_pipeline_cache_entries<rmlui::PipelineConfig>(ShaderType::Rml, rmlui::RmlPipelineConfigVersion);
#endif
  acceptedRows +=
      load_pipeline_cache_entries<clear::PipelineConfig>(ShaderType::Clear, clear::ClearPipelineConfigVersion);
  acceptedRows += load_pipeline_cache_entries<gx::PipelineConfig>(ShaderType::GX, gx::GXPipelineConfigVersion);
  const int ret = sqlite::exec(g_pipelineCacheDb,
      "DELETE FROM pipeline_scene WHERE NOT EXISTS (SELECT 1 FROM pipeline_cache c WHERE c.hash = pipeline_scene.hash);"
      "SELECT scene, hash FROM pipeline_scene;",
      [](int count, char** values, char**) {
        if (count != 2 || values[0] == nullptr || values[1] == nullptr) return;
        const auto scene = static_cast<uint64_t>(std::strtoll(values[0], nullptr, 10));
        const auto hash = static_cast<HashType>(std::strtoll(values[1], nullptr, 10));
        // Only rows accepted by this device/config version may affect warm-up.
        const auto known = g_knownPipelines.find(hash);
        if (scene != 0 && known != g_knownPipelines.end() && known->second.type == ShaderType::GX)
          g_scenePipelines[scene].insert(hash);
      });
  if (ret != SQLITE_OK) Log.warn("Could not load pipeline scene history: {}", sqlite3_errmsg(g_pipelineCacheDb));
  return acceptedRows;
}

static void start_pipeline_cache_writer() {
  if (!prepare_pipeline_cache_db()) {
    return;
  }

  g_pipelineCacheWriterStop = false;
  g_pipelineCacheWriterThread = std::thread(pipeline_cache_writer);
}

static void stop_pipeline_cache_writer() {
  if (g_pipelineCacheWriterThread.joinable()) {
    {
      std::lock_guard lock{g_pipelineCacheWriterMutex};
      g_pipelineCacheWriterStop = true;
    }
    g_pipelineCacheWriterCv.notify_one();
    g_pipelineCacheWriterThread.join();
  } else {
    g_pipelineCacheWriterStop = false;
  }

  g_pipelineCacheWriteQueue.clear();
}

PipelineRef find_pipeline(const clear::PipelineConfig& config, const RenderTargetLayout& layout, bool blocking) {
  remember_pipeline_config(ShaderType::Clear, config, current_frame(), true);
  return resolve_pipeline(ShaderType::Clear, config, layout,
                          blocking ? PipelinePriority::Blocking : PipelinePriority::Normal);
}

/* A GX draw whose pipeline is still compiling is skipped (Wiicompiled's
 * approach): the geometry is missing for the few frames the compile takes,
 * and the frame never stalls (issue #46). Once compiled it lands in
 * g_pipelines and the next frame binds it. This used to block instead, because
 * with a single low-throughput compile thread a short-lived screen (the
 * Classic team-intro splash, ten fresh variants in about a second) lost all
 * its tiles; the worker pool makes that window a few frames wide. MELEE_PIPELINE_SYNC
 * restores the blocking behaviour for A/B. */
void select_hybrid_pipeline(gx::PipelineConfig& config, const RenderTargetLayout& layout) {
  if (!gx::hybrid_ubershaders_enabled()) return;
  gx::PipelineConfig family;
  if (!gx::make_uber_pipeline_config(config, family)) {
    ++g_hybridUnsupportedSelections;
    return;
  }
  ++g_hybridCoveredSelections;
  remember_pipeline_config(ShaderType::GX, config, current_frame(), true);
  const auto specialized = resolve_pipeline(ShaderType::GX, config, layout, PipelinePriority::Background);
  CompiledPipeline ready;
  if (!get_pipeline(specialized, ready)) config = family;
}

PipelineRef find_pipeline(const gx::PipelineConfig& config, const RenderTargetLayout& layout, bool blocking) {
  remember_pipeline_config(ShaderType::GX, config, current_frame(), true);
  return resolve_pipeline(ShaderType::GX, config, layout,
                          blocking || g_pipelineSync ? PipelinePriority::Blocking : PipelinePriority::Normal);
}

#ifdef AURORA_ENABLE_RMLUI
PipelineRef find_pipeline(const rmlui::PipelineConfig& config) {
  remember_pipeline_config(ShaderType::Rml, config, 0, true);
  return resolve_pipeline(ShaderType::Rml, config, {}, PipelinePriority::Blocking);
}
#endif

void rebuild_pipeline_cache() {
  ZoneScoped;
  const auto scene = scene_render_target_layout();
  auto offscreen = scene;
  offscreen.colorAttachmentCount = 1;
  offscreen.sampleCount = 1;
  detail::finalize_render_target_layout(offscreen);
  g_pipelineLayoutKey = scene.key;

  std::vector<KnownPipeline> known;
  {
    std::lock_guard lock{g_pipelineMutex};
    known.reserve(g_knownPipelines.size());
    for (const auto& [hash, pipeline] : g_knownPipelines) {
      known.push_back(pipeline);
    }
  }
  if (gx::hybrid_ubershaders_enabled()) {
    std::stable_sort(known.begin(), known.end(), [](const KnownPipeline& a, const KnownPipeline& b) {
      const auto isUber = [](const KnownPipeline& item) {
        const auto* config = std::get_if<gx::PipelineConfig>(&item.config);
        return config && config->shaderConfig.uberTev;
      };
      return isUber(a) > isUber(b) || (isUber(a) == isUber(b) && a.firstFrameUsed < b.firstFrameUsed);
    });
  } else {
    std::ranges::sort(known, {}, &KnownPipeline::firstFrameUsed);
  }
  /* Rare (startup, MSAA or normal-buffer changes) and it re-queues every
   * known config, so it belongs next to the build counts. */
  Log.info("Queueing {} known pipeline configs for render target layout {:016x}", known.size(), scene.key);
  /* With MSAA every config exists twice: for the scene, and single-sampled for
   * the few draws that go to an offscreen copy. Queue all the scene ones first,
   * so a host that waits for them (scene_pipelines_left) does not also wait for
   * the offscreen ones; those follow behind. */
  const auto queue_all = [&](const RenderTargetLayout& layout) {
    std::deque<PipelineRef> refs;
    for (const auto& pipeline : known) {
      refs.push_back(std::visit(
          [&](const auto& config) {
            return resolve_pipeline(pipeline.type, config, layout, PipelinePriority::Background);
          },
          pipeline.config));
    }
    return refs;
  };
  auto sceneRefs = queue_all(scene);
  {
    std::lock_guard lock{g_pipelineMutex};
    g_sceneWarmup = std::move(sceneRefs);
  }
  if (offscreen.key != scene.key) {
    queue_all(offscreen);
  }
}

uint32_t set_pipeline_scene(uint64_t sceneId, uint32_t maxWaitMs) {
  const char* enabled = std::getenv("MELEE_SCENE_PREWARM");
  if (enabled != nullptr && enabled[0] == '0') sceneId = 0;
  absl::flat_hash_set<PipelineRef> selected;
  {
    std::lock_guard lock{g_pipelineMutex};
    g_pipelineScene = sceneId;
    const auto history = g_scenePipelines.find(sceneId);
    if (sceneId == 0 || history == g_scenePipelines.end()) return 0;
    const auto scene = scene_render_target_layout();
    auto offscreen = scene;
    offscreen.colorAttachmentCount = 1;
    offscreen.sampleCount = 1;
    detail::finalize_render_target_layout(offscreen);
    for (const auto hash : history->second) {
      selected.insert(xxh3_hash(scene.key, hash));
      selected.insert(xxh3_hash(offscreen.key, hash));
    }
    // Keep first-use order inside each group; never demote active draw requests.
    std::stable_partition(g_backgroundPipelineQueue.begin(), g_backgroundPipelineQueue.end(),
        [&](const PendingPipeline& pending) { return selected.contains(pending.hash); });
  }
  const auto remaining = [&] {
    std::lock_guard lock{g_pipelineMutex};
    return static_cast<uint32_t>(std::count_if(selected.begin(), selected.end(),
        [](PipelineRef ref) { return g_pendingPipelines.contains(ref); }));
  };
  const uint32_t before = remaining();
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{maxWaitMs};
  while (remaining() != 0 && std::chrono::steady_clock::now() < deadline) wait_pipelines(1);
  const uint32_t left = remaining();
  Log.info("Scene {:016x}: {} known pipelines pending, {} warmed, {} left", sceneId, before, before - left, left);
  return left;
}

void initialize_pipeline_cache() {
  // Android loads melee-env.txt in main, after static initialization.
  g_pipelineSync = env_flag("MELEE_PIPELINE_SYNC");
  g_pipelineCacheBroken = false;
  g_pipelineCacheWriterStop = false;
  g_pipelineThreadEnd = false;
  g_gpuCachePrunePending = false;

#if defined(__ANDROID__)
  /* Some Android Vulkan drivers crash when pipelines are created off the
   * draw thread. Keep the v0.2 inline path for every GPU. */
  const bool inlineOnly = true;
#else
  const bool inlineOnly = false;
#endif
  if (webgpu::g_backendType == wgpu::BackendType::WebGPU || inlineOnly) {
    g_hasPipelineThread = false;
  } else {
    g_hasPipelineThread = true;
    const unsigned jobs = pipeline_job_count();
    Log.info("Compiling pipelines on {} thread(s){}", jobs, g_pipelineSync ? ", sync mode" : "");
    for (unsigned i = 0; i < jobs; ++i) {
      g_pipelineThreads.emplace_back(pipeline_worker);
    }
  }

  const size_t loadedCount = load_pipeline_cache();
  rebuild_pipeline_cache();
  if (!g_pipelineCacheBroken && loadedCount > 0) {
    g_gpuCachePrunePending = true;
  }

  if (!g_pipelineCacheBroken) {
    start_pipeline_cache_writer();
  }
}

void shutdown_pipeline_cache() {
  if (g_hasPipelineThread) {
    g_pipelineThreadEnd = true;
    g_pipelineQueueCv.notify_all();
    g_pipelineReadyCv.notify_all();
    for (auto& thread : g_pipelineThreads) {
      thread.join();
    }
    g_pipelineThreads.clear();
  }
  g_hasPipelineThread = false;
  log_pipeline_stats();

  stop_pipeline_cache_writer();
  pipeline_cache_abort();
  g_pipelineCacheBroken = false;
  g_pipelinesPerFrame = 0;
  g_gpuCachePrunePending = false;
  g_pipelines.clear();
  g_knownPipelines.clear();
  g_scenePipelines.clear();
  g_pipelineScene = 0;
  g_pipelineLayoutKey.reset();
  g_pipelineQueue.clear();
  g_backgroundPipelineQueue.clear();
  g_pendingPipelines.clear();
  g_deviceBuilt.clear();
  g_sceneWarmup.clear();

  queuedPipelines = 0;
  createdPipelines = 0;
  g_statCreated = 0;
  g_hybridGenericDraws = g_hybridSpecializedDraws = g_hybridSkippedDraws = 0;
  g_hybridCoveredSelections = g_hybridUnsupportedSelections = 0;
  g_statCreateNs = 0;
  g_statCreateMaxNs = 0;
  g_demandedPipelines.clear();
}

void begin_pipeline_frame() {
  if (!g_hasPipelineThread) {
    g_pipelinesPerFrame = 0;
  }
  if (g_pipelineLayoutKey != scene_render_target_layout().key) {
    rebuild_pipeline_cache();
  }
  /* Every ten seconds at 60 Hz, and only when something was built: a
   * scripted run's last line is its total even if it is killed. */
  static uint32_t frames = 0;
  static uint32_t loggedCreated = 0;
  if (++frames % 600 == 0 && g_statCreated.load() != loggedCreated) {
    loggedCreated = g_statCreated.load();
    log_pipeline_stats();
  }
}

#ifdef __EMSCRIPTEN__
// Restore the cache before simulation begins. Without workers, frames build
// only what they draw, so known pipelines would otherwise wait for a launcher.
// wait_pipelines builds the queues on this thread; yielding between slices
// lets the asynchronous creations resolve and the page paint the progress.
extern "C" void browser_prepare_graphics() {
  const uint32_t total = wait_pipelines(0);
  if (!total) return;
  browser_graphics_progress(0, total);
  for (uint32_t left = total; left != 0;) {
    left = wait_pipelines(16);
    browser_graphics_progress(total - left, total);
    browser_yield();
  }
  Log.info("Prepared {} cached browser pipelines before simulation", total);
}
#endif

void end_pipeline_frame() {
  if (!g_hasPipelineThread) {
    pipeline_worker();
  }
}

bool get_pipeline(PipelineRef ref, CompiledPipeline& pipeline) {
  std::lock_guard guard{g_pipelineMutex};
  const auto it = g_pipelines.find(ref);
  if (it == g_pipelines.end()) {
    return false;
  }
#ifdef __EMSCRIPTEN__
  // Newly encountered effects compile off the GPU submission path. Skip only
  // unready draws; startup waits for all initial pipelines before reveal.
  if (!it->second.main && !gx::take_browser_pipeline(ref, it->second.main)) return false;
#endif
  if (!it->second.main) return false;
  pipeline = it->second;
  return true;
}

uint32_t wait_pipelines(uint32_t maxWaitMs) {
  if (!g_hasPipelineThread) {
    /* No worker pool: this thread is the only one that builds pipelines (some
     * Android drivers fail vkCreateGraphicsPipelines off the draw thread), and
     * nothing builds background rows during frames. So spend the caller's
     * idle time building them here, one at a time until the budget is gone;
     * the first always starts, so a build longer than the budget still
     * makes progress. */
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{maxWaitMs};
    while (maxWaitMs != 0 && std::chrono::steady_clock::now() < deadline) {
      PendingPipeline pending;
      {
        std::lock_guard lock{g_pipelineMutex};
        auto& source = !g_pipelineQueue.empty() ? g_pipelineQueue : g_backgroundPipelineQueue;
        if (source.empty()) {
          break;
        }
        pending = std::move(source.front());
        source.pop_front();
      }
      build_pending_pipeline(pending);
    }
  }
  std::unique_lock lock{g_pipelineMutex};
  if (g_hasPipelineThread && maxWaitMs != 0) {
    g_pipelineReadyCv.wait_for(lock, std::chrono::milliseconds{maxWaitMs},
                               [] { return g_pendingPipelines.empty() || g_pipelineThreadEnd; });
  }
  return static_cast<uint32_t>(g_pendingPipelines.size());
}

uint32_t scene_pipelines_left() {
  std::lock_guard lock{g_pipelineMutex};
  // Without workers nothing builds the offscreen rows once frames start, so they count too.
  if (!g_hasPipelineThread) {
    return static_cast<uint32_t>(g_pendingPipelines.size());
  }
  // Several workers finish slightly out of order: a built row behind a pending one
  // still counts, and the result is 0 only once every one of them is built.
  while (!g_sceneWarmup.empty() && !g_pendingPipelines.contains(g_sceneWarmup.front())) {
    g_sceneWarmup.pop_front();
  }
  return static_cast<uint32_t>(g_sceneWarmup.size());
}

} // namespace aurora::gfx

uint32_t aurora_wait_pipelines(uint32_t max_wait_ms) { return aurora::gfx::wait_pipelines(max_wait_ms); }
uint32_t aurora_scene_pipelines_left(void) { return aurora::gfx::scene_pipelines_left(); }
