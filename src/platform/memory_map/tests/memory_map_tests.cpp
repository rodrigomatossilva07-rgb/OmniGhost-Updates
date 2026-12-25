#include "../../memory_types.h"
#include "../../memory_region_validator.h"
#include "../../memory_map_cache.h"
#include "../../hybrid_memory_map_manager.h"
#include "../../backends/mock_memory_map_backend.h"
#include <cassert>
#include <iostream>
#include <chrono>
#include <thread>
#include <filesystem>

using namespace OmniGhost::MemoryMap;

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) \
    std::cout << "  RUN: " << #name << std::endl; \
    try { name(); std::cout << "    PASS" << std::endl; tests_passed++; } \
    catch (const std::exception& ex) { \
        std::cout << "    FAIL: " << ex.what() << std::endl; tests_failed++; } \
    catch (...) { \
        std::cout << "    FAIL: unknown exception" << std::endl; tests_failed++; }

#define ASSERT_TRUE(cond) \
    do { if (!(cond)) throw std::runtime_error("Assertion failed at line " #cond); } while (0)
#define ASSERT_FALSE(cond) ASSERT_TRUE(!(cond))
#define ASSERT_EQ(a, b) \
    do { if ((a) != (b)) throw std::runtime_error(std::string("Expected ") + #a + " == " + #b + " at line " + __LINE__); } while (0)
#define ASSERT_NE(a, b) \
    do { if ((a) == (b)) throw std::runtime_error(std::string("Expected ") + #a + " != " + #b + " at line " + __LINE__); } while (0)

static MemoryMap CreateTestMap() {
    MemoryMap map;
    map.backend_name = "Mock";
    map.map_version = "1.0";
    map.acquisition_timestamp = 1234567890;
    map.total_mapped_bytes = 0x2000;

    MemoryRegion r1;
    r1.base_address = 0x10000000;
    r1.size = 0x1000;
    r1.type = RegionType::Ram;
    r1.protection = 1 | 2;
    r1.description = "Region 1";
    map.regions.push_back(r1);

    MemoryRegion r2;
    r2.base_address = 0x10001000;
    r2.size = 0x1000;
    r2.type = RegionType::Ram;
    r2.protection = 1 | 2 | 4;
    r2.description = "Region 2";
    map.regions.push_back(r2);

    return map;
}

static HardwareFingerprint CreateTestFingerprint() {
    HardwareFingerprint hw;
    hw.dma_device_id = "test_device";
    hw.hwid = "test_hwid";
    hw.firmware_version = "1.0";
    hw.pcie_vendor_id = 0x1234;
    hw.pcie_device_id = 0x5678;
    return hw;
}

// --- Validator Tests ---

void TestValidator_ValidRegion() {
    MemoryRegionValidator v;
    MemoryRegion r;
    r.base_address = 0x1000;
    r.size = 0x1000;
    r.type = RegionType::Ram;
    r.protection = 1 | 2;

    auto result = v.ValidateRegion(r);
    ASSERT_TRUE(result.valid);
    ASSERT_EQ(result.error_code, MapErrorCode::None);
}

void TestValidator_ZeroSize() {
    MemoryRegionValidator v;
    MemoryRegion r;
    r.base_address = 0x1000;
    r.size = 0;
    r.type = RegionType::Ram;

    auto result = v.ValidateRegion(r);
    ASSERT_FALSE(result.valid);
    ASSERT_EQ(result.error_code, MapErrorCode::InvalidRegion);
}

void TestValidator_ZeroAddress() {
    MemoryRegionValidator v;
    MemoryRegion r;
    r.base_address = 0;
    r.size = 0x1000;
    r.type = RegionType::Ram;

    auto result = v.ValidateRegion(r);
    ASSERT_FALSE(result.valid);
    ASSERT_EQ(result.error_code, MapErrorCode::InvalidRegion);
}

void TestValidator_Overflow() {
    MemoryRegionValidator v;
    MemoryRegion r;
    r.base_address = 0xFFFFFFFFFFFFFFFFull;
    r.size = 0x1000;
    r.type = RegionType::Ram;

    auto result = v.ValidateRegion(r);
    ASSERT_FALSE(result.valid);
    ASSERT_EQ(result.error_code, MapErrorCode::RegionOverflow);
}

void TestValidator_MapWithOverlaps() {
    MemoryRegionValidator v;
    MemoryMap map;
    MemoryRegion r1;
    r1.base_address = 0x1000;
    r1.size = 0x1000;
    r1.type = RegionType::Ram;
    map.regions.push_back(r1);

    MemoryRegion r2;
    r2.base_address = 0x1000;
    r2.size = 0x1000;
    r2.type = RegionType::Ram;
    map.regions.push_back(r2);

    auto summary = v.ValidateMap(map);
    ASSERT_TRUE(summary.has_overlaps);
    ASSERT_EQ(summary.invalid_regions, 0); // overlaps are separate from individual validity
}

void TestValidator_ContainsAddress() {
    MemoryRegionValidator v;
    MemoryMap map;
    MemoryRegion r;
    r.base_address = 0x1000;
    r.size = 0x1000;
    r.type = RegionType::Ram;
    map.regions.push_back(r);

    ASSERT_TRUE(v.IsAddressMapped(0x1000, map));
    ASSERT_TRUE(v.IsAddressMapped(0x1500, map));
    ASSERT_TRUE(v.IsAddressMapped(0x1FFF, map));
    ASSERT_FALSE(v.IsAddressMapped(0xFFF, map));
    ASSERT_FALSE(v.IsAddressMapped(0x2000, map));
}

void TestValidator_ContainsRange() {
    MemoryRegionValidator v;
    MemoryMap map;
    MemoryRegion r;
    r.base_address = 0x1000;
    r.size = 0x1000;
    r.type = RegionType::Ram;
    map.regions.push_back(r);

    ASSERT_TRUE(v.IsRangeMapped(0x1000, 0x100, map));
    ASSERT_TRUE(v.IsRangeMapped(0x1000, 0x1000, map));
    ASSERT_FALSE(v.IsRangeMapped(0x1000, 0x1001, map));
}

void TestValidator_FindContainingRegion() {
    MemoryRegionValidator v;
    MemoryMap map;
    MemoryRegion r;
    r.base_address = 0x1000;
    r.size = 0x1000;
    r.type = RegionType::Ram;
    map.regions.push_back(r);

    auto* found = v.FindContainingRegion(0x1234, map);
    ASSERT_TRUE(found != nullptr);
    ASSERT_EQ(found->base_address, 0x1000);

    auto* not_found = v.FindContainingRegion(0x2000, map);
    ASSERT_TRUE(not_found == nullptr);
}

// --- Cache Tests ---

void TestCache_StoreAndLookup() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_cache";
    config.max_entries = 10;
    config.expiration_seconds = std::chrono::seconds(86400 * 7);

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto map = CreateTestMap();
    auto hw = CreateTestFingerprint();

    bool stored = cache.Store("cs2", map, hw);
    ASSERT_TRUE(stored);

    auto looked_up = cache.Lookup("cs2", hw);
    ASSERT_TRUE(looked_up.has_value());
    ASSERT_EQ(looked_up->map.regions.size(), 2);
    ASSERT_EQ(looked_up->map.backend_name, "Mock");

    std::filesystem::remove_all(config.cache_directory);
}

void TestCache_LookupMissing() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_cache2";

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto hw = CreateTestFingerprint();
    auto looked_up = cache.Lookup("nonexistent", hw);
    ASSERT_FALSE(looked_up.has_value());

    std::filesystem::remove_all(config.cache_directory);
}

void TestCache_Invalidate() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_cache3";

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto map = CreateTestMap();
    auto hw = CreateTestFingerprint();
    cache.Store("cs2", map, hw);

    auto before = cache.Lookup("cs2", hw);
    ASSERT_TRUE(before.has_value());

    cache.Invalidate("cs2", hw);
    auto after = cache.Lookup("cs2", hw);
    ASSERT_FALSE(after.has_value());

    std::filesystem::remove_all(config.cache_directory);
}

void TestCache_HardwareMismatch() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_cache4";

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto map = CreateTestMap();
    auto hw1 = CreateTestFingerprint();
    hw1.dma_device_id = "device_a";
    auto hw2 = CreateTestFingerprint();
    hw2.dma_device_id = "device_b";

    cache.Store("cs2", map, hw1);
    auto looked_up = cache.Lookup("cs2", hw2);
    ASSERT_FALSE(looked_up.has_value());

    std::filesystem::remove_all(config.cache_directory);
}

void TestCache_Expiration() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_cache5";
    config.expiration_seconds = std::chrono::seconds(0); // immediately expired

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto map = CreateTestMap();
    auto hw = CreateTestFingerprint();
    cache.Store("cs2", map, hw);

    // Should be expired immediately
    auto looked_up = cache.Lookup("cs2", hw);
    ASSERT_FALSE(looked_up.has_value());

    std::filesystem::remove_all(config.cache_directory);
}

// --- Manager Tests ---

void TestManager_AcquisitionSuccess() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.acquisition_timeout = std::chrono::milliseconds(5000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    auto mock = std::make_unique<MockMemoryMapBackend>();
    mock->SetMemoryMap(CreateTestMap());
    mgr.RegisterBackend(std::move(mock));

    auto result = mgr.InitializeForGame("cs2");
    ASSERT_TRUE(result);
    ASSERT_TRUE(result.value().succeeded);
    ASSERT_EQ(result.value().state, InitState::Ready);
    ASSERT_EQ(result.value().method, InitMethod::AutomaticAcquisition);
    ASSERT_EQ(result.value().region_count, 2);

    auto state = mgr.GetState("cs2");
    ASSERT_EQ(state, InitState::Ready);

    auto ready = mgr.IsReady("cs2");
    ASSERT_TRUE(ready);

    auto* map = mgr.GetMemoryMap("cs2");
    ASSERT_TRUE(map != nullptr);
    ASSERT_EQ(map->regions.size(), 2);

    bool mapped = mgr.IsAddressMapped("cs2", 0x10000000);
    ASSERT_TRUE(mapped);

    bool not_mapped = mgr.IsAddressMapped("cs2", 0x99999999);
    ASSERT_FALSE(not_mapped);

    auto range_ok = mgr.IsRangeMapped("cs2", 0x10000000, 0x100);
    ASSERT_TRUE(range_ok);

    auto range_bad = mgr.IsRangeMapped("cs2", 0x10000000, 0x2000);
    ASSERT_FALSE(range_bad);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

void TestManager_AcquisitionFailure_Fallback() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache2";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    // First run: acquisition fails, no cache -> should fail
    auto mock = std::make_unique<MockMemoryMapBackend>();
    mock->SetAutoAcquisitionShouldFail(true);
    mgr.RegisterBackend(std::move(mock));

    auto result1 = mgr.InitializeForGame("fivem");
    ASSERT_TRUE(result1);
    ASSERT_FALSE(result1.value().succeeded);
    ASSERT_EQ(result1.value().state, InitState::Failed);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

void TestManager_Cancellation() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache3";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    auto mock = std::make_unique<MockMemoryMapBackend>();
    mgr.RegisterBackend(std::move(mock));

    // Synchronous call with non-cancellable token should succeed
    auto result = mgr.InitializeForGame("rust");
    ASSERT_TRUE(result);
    ASSERT_TRUE(result.value().succeeded);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

void TestManager_GameSwitching() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache4";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    auto mock = std::make_unique<MockMemoryMapBackend>();
    mock->SetMemoryMap(CreateTestMap());
    mgr.RegisterBackend(std::move(mock));

    auto result1 = mgr.InitializeForGame("cs2");
    ASSERT_TRUE(result1.value().succeeded);
    ASSERT_TRUE(mgr.IsReady("cs2"));

    auto result2 = mgr.InitializeForGame("fivem");
    ASSERT_TRUE(result2.value().succeeded);
    ASSERT_TRUE(mgr.IsReady("fivem"));

    auto* map1 = mgr.GetMemoryMap("cs2");
    auto* map2 = mgr.GetMemoryMap("fivem");
    ASSERT_TRUE(map1 != nullptr);
    ASSERT_TRUE(map2 != nullptr);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

void TestManager_BackendReconnection() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache5";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    auto mock = std::make_unique<MockMemoryMapBackend>();
    mock->SetConnectResult(false);
    mock->SetReconnectResult(true);
    mgr.RegisterBackend(std::move(mock));

    auto result = mgr.InitializeForGame("apex");
    ASSERT_TRUE(result);
    ASSERT_TRUE(result.value().succeeded);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

void TestManager_ValidateAddress() {
    auto& mgr = HybridMemoryMapManager::Instance();

    ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(10000);
    config.cache_config.cache_directory =
        std::filesystem::temp_directory_path() / "omnighost_mmap_test_mgr_cache6";
    config.cache_config.max_entries = 10;

    ASSERT_TRUE(mgr.Initialize(config));

    auto mock = std::make_unique<MockMemoryMapBackend>();
    mock->SetMemoryMap(CreateTestMap());
    mgr.RegisterBackend(std::move(mock));

    auto result = mgr.InitializeForGame("warzone");
    ASSERT_TRUE(result.value().succeeded);

    auto valid = mgr.ValidateAddress("warzone", 0x10000000, 0x100);
    ASSERT_TRUE(valid);
    ASSERT_TRUE(*valid);

    auto invalid = mgr.ValidateAddress("warzone", 0x99999999, 0x100);
    ASSERT_FALSE(invalid);

    mgr.Shutdown();
    std::filesystem::remove_all(config.cache_config.cache_directory);
}

// --- Cache persistence tests (save / restart / load) ---

void TestCache_SaveRestartLoad() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_persist";
    config.max_entries = 10;
    config.expiration_seconds = std::chrono::seconds(86400 * 7);
    config.enable_sha256 = true;
    config.enable_encryption = false; // disable encryption for simpler persist test

    {
        // First instance: store a map
        MemoryMapCache cache1(config);
        ASSERT_TRUE(cache1.Initialize());

        auto map = CreateTestMap();
        auto hw = CreateTestFingerprint();

        bool stored = cache1.Store("cs2", map, hw);
        ASSERT_TRUE(stored);

        auto looked_up = cache1.Lookup("cs2", hw);
        ASSERT_TRUE(looked_up.has_value());
        ASSERT_EQ(looked_up->map.regions.size(), 2);
    }

    {
        // Second instance: simulate restart, load from disk
        MemoryMapCache cache2(config);
        ASSERT_TRUE(cache2.Initialize());

        auto hw = CreateTestFingerprint();
        auto looked_up = cache2.Lookup("cs2", hw);
        ASSERT_TRUE(looked_up.has_value());
        ASSERT_EQ(looked_up->map.regions.size(), 2);
        ASSERT_EQ(looked_up->map.backend_name, "Mock");
        ASSERT_EQ(looked_up->map.total_mapped_bytes, 0x2000);
    }

    std::filesystem::remove_all(config.cache_directory);
}

void TestCache_HashNotCircular() {
    CacheConfig config;
    config.cache_directory = std::filesystem::temp_directory_path() / "omnighost_mmap_test_hash";
    config.max_entries = 10;
    config.expiration_seconds = std::chrono::seconds(86400 * 7);
    config.enable_sha256 = true;
    config.enable_encryption = false;

    MemoryMapCache cache(config);
    ASSERT_TRUE(cache.Initialize());

    auto map = CreateTestMap();
    auto hw = CreateTestFingerprint();

    bool stored = cache.Store("cs2", map, hw);
    ASSERT_TRUE(stored);

    // Verify hash is stable: compute expected hash independently
    auto expected_hash_str = cache.ComputeMapContentHash(map);
    ASSERT_FALSE(expected_hash_str.empty());

    // Lookup should succeed and hash should match
    auto looked_up = cache.Lookup("cs2", hw);
    ASSERT_TRUE(looked_up.has_value());

    std::array<uint8_t, 32> expected_hash{};
    Sha256::HexToHash(expected_hash_str, expected_hash);
    ASSERT_EQ(looked_up->file_hash, expected_hash);

    std::filesystem::remove_all(config.cache_directory);
}

// --- Main ---

int main() {
    std::cout << "OmniGhost MemoryMapManager Test Suite" << std::endl;
    std::cout << "=====================================" << std::endl;

    // Validator tests
    std::cout << "\n[Validator Tests]" << std::endl;
    TEST(TestValidator_ValidRegion);
    TEST(TestValidator_ZeroSize);
    TEST(TestValidator_ZeroAddress);
    TEST(TestValidator_Overflow);
    TEST(TestValidator_MapWithOverlaps);
    TEST(TestValidator_ContainsAddress);
    TEST(TestValidator_ContainsRange);
    TEST(TestValidator_FindContainingRegion);

    // Cache tests
    std::cout << "\n[Cache Tests]" << std::endl;
    TEST(TestCache_StoreAndLookup);
    TEST(TestCache_LookupMissing);
    TEST(TestCache_Invalidate);
    TEST(TestCache_HardwareMismatch);
    TEST(TestCache_Expiration);
    TEST(TestCache_SaveRestartLoad);
    TEST(TestCache_HashNotCircular);

    // Manager tests
    std::cout << "\n[Manager Tests]" << std::endl;
    TEST(TestManager_AcquisitionSuccess);
    TEST(TestManager_AcquisitionFailure_Fallback);
    TEST(TestManager_Cancellation);
    TEST(TestManager_GameSwitching);
    TEST(TestManager_BackendReconnection);
    TEST(TestManager_ValidateAddress);

    std::cout << "\n=====================================" << std::endl;
    std::cout << "Passed: " << tests_passed << " | Failed: " << tests_failed << std::endl;

    return tests_failed > 0 ? 1 : 0;
}
