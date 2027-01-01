#pragma once
#include "src/project/third_party/ImGui/imgui.h"
#include "components/menu_tab.h"
#include "theme/theme.h"

namespace CyberWidgets {
    enum class TextTone { Primary, Secondary, Accent, Success, Warning, Error, Info };
    enum class ButtonStyle { Primary, Secondary, Ghost, Destructive };
    enum class HealthStatus { Ok, Warning, Error };
    enum class ModalResult { None, Confirmed, Cancelled };
    enum class StatusColor { Neutral, Success, Warning, Error, Info };
}

#include <cstddef>
#include <vector>
#include <algorithm>
#include <cfloat>
#include <functional>
#include <string>
#include <utility>
#include <chrono>

namespace CyberWidgets {





    bool ToggleSwitch(const char* label, bool* v);
    bool Button(const char* label, ButtonStyle style = ButtonStyle::Secondary,
                const ImVec2& size = ImVec2(0, 0), bool enabled = true);
    inline bool Button(const std::string& label, ButtonStyle style = ButtonStyle::Secondary,
                       const ImVec2& size = ImVec2(0, 0), bool enabled = true) {
        return Button(label.c_str(), style, size, enabled);
    }
    bool LoadingButton(const char* label, const char* pending_label, bool pending,
                       ButtonStyle style = ButtonStyle::Primary,
                       const ImVec2& size = ImVec2(0, 0), bool enabled = true);
    bool CyberButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    bool GoldButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    inline bool GoldButton(const std::string& label, const ImVec2& size = ImVec2(0, 0)) {
        return GoldButton(label.c_str(), size);
    }
    bool GhostButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    bool DangerButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    bool SidebarButton(const char* label, bool active,
                       void(*icon_fn)(ImDrawList*, ImVec2, float, ImU32) = nullptr,
                       float height = 0.0f);
    void SectionTitle(const char* title);
    void Separator();
    bool SliderFloat(const char* label, float* v, float v_min, float v_max, const char* format = "%.1f", const std::string& history_id = "");
    bool Combo(const char* label, int* current_item, const char* const items[], int items_count);
    bool Combo(const char* label, int* current_item, const char* const items[], int items_count, const std::string& history_id);
    bool Combo(const char* label, int* current_item, bool (*items_getter)(void*, int, const char**), void* data, int items_count);
    bool ToggleSwitch(const char* label, bool* v, const std::string& history_id);
    bool SliderInt(const char* label, int* v, int v_min, int v_max, const char* format = "%d");
    bool InputField(const char* id, char* buffer, std::size_t buffer_size,
                    const char* hint = nullptr, ImGuiInputTextFlags flags = 0,
                    float width = -1.0f, bool default_focus = false);
    bool PasswordField(const char* id, char* buffer, std::size_t buffer_size,
                       bool* reveal, const char* hint = nullptr,
                       ImGuiInputTextFlags flags = 0, float width = -1.0f,
                       bool default_focus = false);
    bool TextInput(const char* label, char* buffer, std::size_t buffer_size,
                   const char* hint = nullptr);
    bool InputInt(const char* label, int* value);
    void TextLine(const char* text, TextTone tone = TextTone::Primary);
    inline void TextLine(const std::string& text, TextTone tone = TextTone::Primary) {
        TextLine(text.c_str(), tone);
    }
    void TextLineF(TextTone tone, const char* format, ...);
void KeyValueRow(const char* label, const char* value);
    inline void KeyValueRow(const char* label, const std::string& value) {
        KeyValueRow(label, value.c_str());
    }
    void HealthRow(const char* label, const char* value, HealthStatus status);
    void StatusBadge(const char* label, bool online);
    void Badge(const char* label, TextTone tone = TextTone::Secondary);
    inline void Badge(const std::string& label, TextTone tone = TextTone::Secondary) {
        Badge(label.c_str(), tone);
    }
    void HelpMarker(const char* description);
    void InlineMessage(const char* message, TextTone tone = TextTone::Info,
                       const char* error_id = nullptr);
    bool EmptyState(const char* title, const char* description,
                    const char* action_label = nullptr);
    void SkeletonLine(float width = -1.0f, float height = 14.0f);
    void BeginSurfaceList(const char* id, float height);
    void EndSurfaceList();

    void BeginCard(const char* title, float cardWidth = 0.f);
    inline void BeginCard(const std::string& title, float cardWidth = 0.f) {
        BeginCard(title.c_str(), cardWidth);
    }
    void EndCard();
    void CardGap(float y = 10.f);
    void BeginCardRow(int columns = 2);
    void NextCardColumn();
    void EndCardRow();
    float CardRowHalfWidth();
    float CardContentWidth();

    void DrawHeader(const ImVec2& wp, const ImVec2& ws, float fps, bool dma_ok,
                    const char* build, int ping_ms = -1, int players = -1);
    void DrawFooter(const ImVec2& wp, const ImVec2& ws, float fps, bool dma_ok,
                    const char* build, int ping_ms = -1, int players = -1);
    void DrawSidebar(const ImVec2& wp, const ImVec2& ws, MenuTab* current_tab);

    bool SearchBar(const char* hint = "Search features...");
    bool PassSearch(const char* label);

    void Spinner(const char* id, float radius = 7.0f, float thickness = 2.0f,
                 TextTone tone = TextTone::Accent);
    inline void Spinner(const std::string& id, float radius = 7.0f, float thickness = 2.0f,
                        TextTone tone = TextTone::Accent) {
        Spinner(id.c_str(), radius, thickness, tone);
    }
    void DrawSpinner(ImDrawList* draw, ImVec2 center, float radius = 7.0f,
                     float thickness = 2.0f, TextTone tone = TextTone::Accent);


    void DrawHardwareStatusWidget();
    void DrawMetricGraph(const char* label, const std::vector<float>& data, float width, float height, ImU32 color);
    void DrawMetricGraphInt(const char* label, const std::vector<int>& data, float width, float height, ImU32 color);

    enum class ToastType { Info, Success, Error, Warning };
    using ToastActionCallback = void(*)();
    void Notify(const char* msg, ToastType type = ToastType::Success);
    void Notify(const char* msg, ToastType type, float duration_seconds);
    void NotifyUpdate(const char* msg, ToastType type = ToastType::Success,
                      float duration_seconds = 2.2f);
    void NotifyAdmin(const char* msg, ToastType type = ToastType::Info,
                     float duration_seconds = 2.8f);
    void NotifyAction(const char* msg, ToastType type, const char* action_label,
                      ToastActionCallback callback);
    void DrawToasts();
    void CopyToClipboard(const char* text, const char* feedback = "Copiado");

    void OpenModal(const char* id);
    bool BeginModal(const char* id, const char* title, float width = 440.0f);
    void EndModal();
    ModalResult ConfirmModal(const char* id, const char* title, const char* message,
                             const char* confirm_label, const char* cancel_label = "Cancelar",
                             ButtonStyle confirm_style = ButtonStyle::Destructive,
                             float width = 440.0f);

    enum class ThemeId { Dark = 0, Cyber, Purple, Gold, Matrix, Red, Blue, White };
    void SetTheme(ThemeId id);
    bool ThemeCombo(const char* label);

    void ColorEditU32(const char* label, ImU32* col);

    enum class VisualState {
        Normal,
        Loading,
        Unavailable,
        Error,
        Empty,
        Retry
    };


    bool DrawVisualState(
        VisualState state,
        const char* message = nullptr,
        const char* actionLabel = nullptr,
        bool (*actionCallback)() = nullptr,
        float width = -1.0f);

    bool DrawLoadingState(const char* message = "A carregar...", float width = -1.0f);
    bool DrawUnavailableState(const char* message = "Indisponível", const char* actionLabel = "Tentar novamente", bool (*actionCallback)() = nullptr, float width = -1.0f);
    bool DrawErrorState(const char* message = "Ocorreu um erro", const char* actionLabel = "Tentar novamente", bool (*actionCallback)() = nullptr, float width = -1.0f);
    bool DrawEmptyState(const char* title = "Nenhum item", const char* description = nullptr, const char* actionLabel = nullptr, const char* actionCallback = nullptr, float width = -1.0f);
    bool DrawRetryState(const char* message = "Falha na operação", const char* actionLabel = "Tentar novamente", bool (*actionCallback)() = nullptr, float width = -1.0f);


    template<typename T>
    void VirtualizedList(
        const char* id,
        const std::vector<T>& items,
        float itemHeight,
        float containerHeight,
        std::function<void(const T&, int, bool)> renderItem,
        [[maybe_unused]] float rowHeight,
        [[maybe_unused]] float listHeight,
        [[maybe_unused]] std::function<void(const T&, int, bool)> renderItem2,
        [[maybe_unused]] bool allowSelection,
        int* selectedIndex)
    {
        if (items.empty() || containerHeight <= 0.0f || itemHeight <= 0.0f) return;

        ImGui::PushID(id);
        ImGui::BeginChild(id, ImVec2(0, containerHeight), true);

        const float scrollY = ImGui::GetScrollY();


        int startIdx = static_cast<int>(scrollY / itemHeight);
        int endIdx = static_cast<int>((scrollY + containerHeight) / itemHeight) + 1;
        startIdx = std::max(0, startIdx);
        endIdx = std::min(static_cast<int>(items.size()), endIdx);


        if (startIdx > 0) {
            ImGui::Dummy(ImVec2(0, startIdx * itemHeight));
        }


        for (int i = startIdx; i < endIdx; ++i) {
            bool isSelected = selectedIndex && *selectedIndex == i;
            renderItem(items[i], i, isSelected);
        }


        const float endY = (items.size() - endIdx) * itemHeight;
        if (endY > 0) {
            ImGui::Dummy(ImVec2(0, endY));
        }

        ImGui::EndChild();
        ImGui::PopID();
    }


    class ProgressDialog {
    public:
        struct Config {
            const char* title = "A processar...";
            const char* message = nullptr;
            bool cancellable = true;
            const char* cancelLabel = "Cancelar";
            float minDuration = 0.5f;
            bool showProgressBar = true;
            bool showTimeElapsed = true;
            float width = 400.0f;
        };

        ProgressDialog() = default;
        ~ProgressDialog() = default;

        ProgressDialog(const ProgressDialog&) = delete;
        ProgressDialog& operator=(const ProgressDialog&) = delete;


        void Open(const Config& config = Config()) noexcept;


        void SetProgress(float progress, const char* message = nullptr) noexcept;


        [[nodiscard]] float GetProgress() const noexcept { return progress_; }


        [[nodiscard]] const std::string& GetMessage() const noexcept { return message_; }


        [[nodiscard]] bool IsCancelled() const noexcept { return cancelled_; }


        void Cancel() noexcept { cancelled_ = true; }


        void Close() noexcept;


        [[nodiscard]] bool IsOpen() const noexcept { return open_; }


        [[nodiscard]] float GetElapsedSeconds() const noexcept;


        [[nodiscard]] const Config& GetConfig() const noexcept { return config_; }

    private:
        Config config_;
        bool open_ = false;
        bool cancelled_ = false;
        float progress_ = 0.0f;
        std::string message_;
        std::chrono::steady_clock::time_point startTime_;
        bool minDurationMet_ = false;
    };

}


