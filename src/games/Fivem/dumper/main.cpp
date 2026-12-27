#include "includes.h"

#include <xmmintrin.h>

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

Present oPresent = nullptr;
HWND window = nullptr;
WNDPROC oWndProc = nullptr;
ID3D11Device* pDevice = nullptr;
ID3D11DeviceContext* pContext = nullptr;
ID3D11RenderTargetView* mainRenderTargetView = nullptr;

bool init = false;
char versionBuf[64] = "2372";
bool terminateAfterDump = true;

std::vector<std::string> g_resultLines;
std::vector<std::string> g_missingNames;
std::string g_outputPath;
int g_foundCount = 0;
bool g_scanDone = false;

struct SigEntry
{
	const char* name;
	const char* pattern;
	bool ripRelative;
};

constexpr SigEntry kOffsetSignatures[] = {
	{ "WorldPTR", "48 8B 05 ? ? ? ? 48 8B 48 08 48 85 C9 74 52 8B 81", true },
	{ "Replay Interface", "48 8D 0D ? ? ? ? 48 8B D7 E8 ? ? ? ? 48 8D 0D ? ? ? ? 8A D8 E8 ? ? ? ? 84 DB 75 13 48 8D 0D", true },
	{ "W2S", "48 89 5C 24 ? 55 56 57 48 83 EC 70 65 4C 8B 0C 25", false },
	{ "Bone Pos", "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC 60 48 8B 01 41 8B E8 48 8B F2 48 8B F9 33 DB", false },
	{ "Camera", "48 8B 05 ? ? ? ? 4A 8B 1C F0", true },
	{ "ViewPort", "48 8B 15 ?? ?? ?? ?? 48 8D 2D ?? ?? ?? ?? 48 8B CD", true },
	{ "Waypoint", "4C 8D 05 ? ? ? ? 0F B7 C1", true },
	{ "Pickpdata", "48 8B 05 ? ? ? ? 48 8B 1C F8 8B", true },
	{ "Global", "4C 8D 05 ? ? ? ? 4D 8B 08 4D 85 C9 74 11", true },
};

constexpr SigEntry kNativeSignatures[] = {
	{ "Pointer To Handle", "48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC 20 8B 15 ? ? ? ? 48 8B F9 48 83 C1 10 33 DB", false },
	{ "Disable Control Action", "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC 20 41 8A F0 8B DA 8B F9", false },
	{ "Set Vehicle Fixed", "40 53 48 83 EC 20 E8 ? ? ? ? 48 8B D8 48 85 C0 74 28 4C 8B 10", false },
	{ "Set Vehicle Deformation Fixed", "48 89 5C 24 ? 57 48 83 EC 40 48 83 B9 ? ? ? ? ? 48 8B D9", false },
	{ "Set Plate Index", "40 53 48 83 EC 20 48 8B DA E8 ? ? ? ? 48 85 C0 74 10 48 8B 48 48", false },
	{ "Get Player Name", "40 53 48 83 EC 20 80 3D ? ? ? ? ? 8B D9 74 22", false },
	{ "Network Request Control Of Entity", "48 89 5C 24 ? 57 48 83 EC 20 8B D9 E8 ? ? ? ? 84 C0", false },
	{ "Network Has Control Of Entity", "48 83 EC 28 E8 ? ? ? ? 48 85 C0 74 1F 48 8B 88 ? ? ? ? 48 85 C9 74 0F", false },
	{ "Toggle Vehicle Mod", "48 89 5C 24 ? 57 48 83 EC 20 41 8A F8 8B DA 83 FA 0A", false },
	{ "Set Vehicle Mod", "48 89 5C 24 ? 48 89 6C 24 ? 56 57 41 56 48 83 EC 30 41 8A E9", false },
	{ "Get Num Vehicle Mod", "40 53 48 83 EC 20 8B DA 83 FA 0A 7E 10 8D 42 F5 83 F8 0D 77 05 83 C3 19 EB 03 83 EB 0E E8 ? ? ? ? 48 85 C0 74 2C", false },
	{ "Request Model", "48 89 5C 24 ? 48 89 7C 24 ? 55 48 8B EC 48 83 EC 50 8B 45 18", false },
	{ "Has Model Loaded", "48 89 7C 24 ? 55 48 8B EC 48 83 EC 20 8B 45 18 BF", false },
	{ "Clear Ped Blood", "40 53 48 83 EC 20 8A 91 ? ? ? ? 48 8B D9 80 FA FF 74 51", false },
	{ "Set Vehicle Undriveable", "40 53 48 83 EC 20 8A DA E8 ? ? ? ? 48 85 C0 74 20 84 DB", false },
	{ "Create Vehicle", "48 89 5C 24 ? 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 50 F3 0F 10 02", false },
	{ "Is A Valid Model", "48 83 EC 28 8B 44 24 38 48 8D 54 24 ? C7 44 24 ? ? ? ? ? 0D ? ? ? ? 25 ? ? ? ? 89 44 24 38 E8 ? ? ? ? 0F B7 44 24 ? 66 89 44 24 ? 8B 44 24 38 0D ? ? ? ? 0F BA F0 1C 0F B7 C8", false },
	{ "Set Vehicle Forwad Speed", "40 53 48 83 EC 40 0F 29 74 24 ? 48 8B D9 0F 28 F1 E8 ? ? ? ? 48 8B 03", false },
	{ "Set Local Player Visible Locally", "48 89 5C 24 ? 57 48 83 EC 30 40 8A F9 E8 ? ? ? ? 48 8B D8 48 85 C0 74 6D", false },
};

void InitImGui()
{
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;
	ImGui_ImplWin32_Init(window);
	ImGui_ImplDX11_Init(pDevice, pContext);
}

LRESULT __stdcall WndProc(const HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam))
		return true;

	return CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
}

static std::string SanitizeBuildLabel(const char* raw)
{
	std::string out;
	for (const char* p = raw; *p && out.size() < 32; ++p)
	{
		const char c = *p;
		const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
			(c >= 'A' && c <= 'Z') || c == '.' || c == '_' || c == '-';
		if (ok)
			out.push_back(c);
	}
	if (out.empty())
		out = "2372";
	return out;
}

static uint64_t ResolveRipRelative(uint64_t address)
{
	const int32_t displacement = *reinterpret_cast<int32_t*>(address + 3);
	return static_cast<uint64_t>(static_cast<int64_t>(address) + displacement + 7);
}

static void RunScan()
{
	g_resultLines.clear();
	g_missingNames.clear();
	g_outputPath.clear();
	g_foundCount = 0;
	g_scanDone = false;

	const HMODULE gameModule = GetModuleHandleA(nullptr);
	if (!gameModule)
	{
		g_resultLines.push_back("ERROR: game module base unavailable.");
		g_scanDone = true;
		return;
	}
	const uint64_t baseAddr = reinterpret_cast<uint64_t>(gameModule);

	const std::string buildLabel = SanitizeBuildLabel(versionBuf);
	const std::string outputDir = "C:\\Offs";
	const std::string outputPath = outputDir + "\\" + buildLabel + ".txt";
	CreateDirectoryA(outputDir.c_str(), nullptr);

	std::ofstream file(outputPath);
	if (!file.is_open())
	{
		g_resultLines.push_back("ERROR: could not open " + outputPath);
		g_scanDone = true;
		return;
	}

	auto writeEntry = [&](const SigEntry& entry)
	{
		uint64_t address = CustomAPII::ScanSignature(baseAddr, entry.pattern);
		if (!address)
		{
			g_missingNames.push_back(entry.name);
			file << "// MISS: " << entry.name << " (signature not found)\n";
			return;
		}
		if (entry.ripRelative)
			address = ResolveRipRelative(address);
		++g_foundCount;
		file << "{E(\"" << entry.name << "\") , 0x" << std::hex << (address - baseAddr) << "},\n";
	};

	for (const SigEntry& entry : kOffsetSignatures)
		writeEntry(entry);
	file << "\n//---------------------------------------- Natives Now -----------------------------------\n\n";
	for (const SigEntry& entry : kNativeSignatures)
		writeEntry(entry);
	file.close();

	g_outputPath = outputPath;
	g_scanDone = true;
	g_resultLines.push_back("Wrote " + std::to_string(g_foundCount) + " offsets to " + outputPath + ".");
	if (!g_missingNames.empty())
		g_resultLines.push_back(std::to_string(g_missingNames.size()) + " signature(s) missed - see comments in the file.");

	if (terminateAfterDump && g_foundCount > 0)
		TerminateProcess(GetCurrentProcess(), 0);
}

HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
	if (!init)
	{
		if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&pDevice)))
		{
			pDevice->GetImmediateContext(&pContext);
			DXGI_SWAP_CHAIN_DESC sd;
			pSwapChain->GetDesc(&sd);
			window = sd.OutputWindow;
			ID3D11Texture2D* pBackBuffer;
			pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer);
			pDevice->CreateRenderTargetView(pBackBuffer, NULL, &mainRenderTargetView);
			pBackBuffer->Release();
			oWndProc = (WNDPROC)SetWindowLongPtr(window, GWLP_WNDPROC, (LONG_PTR)WndProc);
			InitImGui();
			init = true;
		}
		else
			return oPresent(pSwapChain, SyncInterval, Flags);
	}

	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	ImGui::Begin("Educational Memory Finder | EMF");
	ImGui::InputText("Game build##emfversion", versionBuf, IM_ARRAYSIZE(versionBuf));
	ImGui::Checkbox("Terminate game after dump##emfterm", &terminateAfterDump);
	ImGui::TextDisabled("Output: C:\\Offs\\<build>.txt");

	if (ImGui::Button("Find"))
		RunScan();

	if (g_scanDone)
	{
		for (const std::string& line : g_resultLines)
			ImGui::TextWrapped("%s", line.c_str());
		for (const std::string& name : g_missingNames)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.45f, 1.0f));
			ImGui::TextDisabled("miss: %s", name.c_str());
			ImGui::PopStyleColor();
		}
	}
	ImGui::End();

	ImGui::Render();
	pContext->OMSetRenderTargets(1, &mainRenderTargetView, NULL);
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	return oPresent(pSwapChain, SyncInterval, Flags);
}

DWORD WINAPI MainThread(LPVOID lpReserved)
{
	while (kiero::init(kiero::RenderType::D3D11) != kiero::Status::Success)
		Sleep(50);

	kiero::bind(8, (void**)&oPresent, hkPresent);
	return TRUE;
}

BOOL WINAPI DllMain(HMODULE hMod, DWORD dwReason, LPVOID lpReserved)
{
	switch (dwReason)
	{
	case DLL_PROCESS_ATTACH:
		DisableThreadLibraryCalls(hMod);
		CreateThread(nullptr, 0, MainThread, hMod, 0, nullptr);
		break;
	case DLL_PROCESS_DETACH:
		kiero::shutdown();
		break;
	}
	return TRUE;
}