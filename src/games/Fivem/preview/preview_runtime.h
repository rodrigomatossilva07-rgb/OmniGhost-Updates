#pragma once

#include "window/ui/ui_models.h"

#include <mutex>
#include <string>
#include <vector>

namespace esp {
    extern Config config;
}

namespace aimbot {
    extern Config config;
    void ApplyLegitProfile();
    void ApplyRageProfile();
}

namespace aim_type {
    extern Config config;

    void Initialize();
    bool Connect(DeviceType type);
    void Disconnect(DeviceType type);
    bool Test(DeviceType type);
    bool IsConnected();
    const char* StatusText();
}

namespace vehicle_esp {
    extern Config config;
}

namespace friends {
    extern Config config;
    extern std::vector<FriendEntry> friend_list;
    extern std::vector<PlayerEntry> player_list;
    extern std::mutex list_mutex;

    void Initialize();
    bool IsFriend(uint32_t id);
    bool IsFriendPed(uintptr_t ped);
    void AddFriend(const std::string& name, uint32_t id, bool prox = false);
    void RemoveFriend(uint32_t id);
    void AddClosestAsFriend();
    void KickClosestFromFriends();
    void UpdatePlayerList();
    bool ExportFriendsClipboard();
    bool ImportFriendsClipboard();
}

namespace preview_runtime {

    struct Status {
        float fps = 144.0f;
        int ping_ms = 11;
        int players = 32;
        bool dma_connected = true;
        const char* build = "3.2";
    };

    const Status& GetStatus();
    void Initialize();

}



namespace makcu_wrapper {
    bool IsConnected();
}

