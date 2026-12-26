// Minimal ATL stub so the prebuilt KeyAuth library_x64.lib links without
// the ATL SDK installed. Only the symbols actually referenced by the
// KeyAuth object file are provided.
namespace ATL {

class CAtlBaseModule {
public:
    CAtlBaseModule() noexcept = default;
    ~CAtlBaseModule() noexcept = default;
};

CAtlBaseModule _AtlBaseModule;

} // namespace ATL
