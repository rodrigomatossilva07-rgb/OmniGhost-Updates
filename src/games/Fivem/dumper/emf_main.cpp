#include "emf_common.h"

#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <commdlg.h>
#include <shellapi.h>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{

std::string ToUtf8(const std::wstring& text)
{
	if (text.empty()) return {};
	const int length = ::WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
	if (length <= 0) return {};
	std::string out(static_cast<size_t>(length), '\0');
	::WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), length, nullptr, nullptr);
	out.pop_back();
	return out;
}

std::wstring ToWide(const std::string& text)
{
	if (text.empty()) return {};
	const int length = ::MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
	if (length <= 0) return {};
	std::wstring out(static_cast<size_t>(length), L'\0');
	::MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), length);
	out.pop_back();
	return out;
}

std::string NowUtcIso()
{
	SYSTEMTIME utc{};
	::GetSystemTime(&utc);
	char buffer[40] = {};
	std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02dT%02u:%02u:%02uZ",
		utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
	return buffer;
}

std::string Hex(uint64_t value)
{
	char buffer[32] = {};
	std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
	return buffer;
}

std::string JsonEscape(const std::string& text)
{
	std::string out;
	out.reserve(text.size() + 8);
	for (const char c : text)
	{
		switch (c)
		{
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if (static_cast<unsigned char>(c) < 0x20)
			{
				char buffer[8] = {};
				std::snprintf(buffer, sizeof(buffer), "\\u%04X", static_cast<unsigned>(c));
				out += buffer;
			}
			else
			{
				out += c;
			}
		}
	}
	return out;
}

struct AppState
{
	std::string exePath;
	bool exeLoaded{ false };
	std::vector<uint8_t> fileBytes;
	emf::PeInfo pe;
	bool peOk{ false };
	std::string peError;

	std::vector<emf::BuildDb> sigDbs;
	std::vector<emf::KnownBuildTable> knownTables;
	std::string knownCurrentBuild;
	std::string dbError;

	emf::Detection detection;
	emf::ScanReport report;
	bool haveReport{ false };
	uint32_t selectedBuild{ 0 };
	bool buildOverridden{ false };
	uint32_t customBuild{ 0 };
	char customBuildText[32] = {};

	std::string status;
	bool statusError{ false };
};

AppState g;

std::string ResolveBuild()
{
	if (g.buildOverridden && g.customBuild > 0) return std::to_string(g.customBuild);
	if (g.selectedBuild > 0) return std::to_string(g.selectedBuild);
	if (g.detection.resolvedBuild > 0) return std::to_string(g.detection.resolvedBuild);
	return "0";
}

void LoadExe(const std::string& path)
{
	g.exePath = path;
	g.exeLoaded = false;
	g.peOk = false;
	g.haveReport = false;
	g.peError.clear();

	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		g.status = "Cannot open " + path;
		g.statusError = true;
		return;
	}
	g.fileBytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	file.close();
	if (g.fileBytes.empty())
	{
		g.status = "File is empty: " + path;
		g.statusError = true;
		return;
	}

	if (!emf::ParsePeFile(g.fileBytes, g.pe, g.peError))
	{
		g.status = "PE parse failed: " + g.peError;
		g.statusError = true;
		return;
	}
	g.peOk = true;

	emf::Detection detection;
	detection.exePath = path;
	detection.exeFound = true;
	detection.buildFromName = emf::DetectBuildFromFileName(path);
	{
		std::string versionError;
		emf::ReadVersionResource(g.fileBytes, detection.fileVersion, detection.productVersion, versionError);
	}
	for (const emf::KnownBuildTable& table : g.knownTables)
		detection.knownTableBuilds.push_back(table.build);
	for (const emf::BuildDb& db : g.sigDbs)
		detection.signatureDbBuilds.push_back(db.build);

	uint32_t buildFromVersion = 0;
	for (const std::string& version : { detection.fileVersion, detection.productVersion })
	{
		size_t i = 0;
		while (i < version.size())
		{
			if (!std::isdigit(static_cast<unsigned char>(version[i])))
			{
				++i;
				continue;
			}
			size_t j = i;
			uint32_t digits = 0;
			int count = 0;
			while (j < version.size() && std::isdigit(static_cast<unsigned char>(version[j])))
			{
				digits = digits * 10 + static_cast<uint32_t>(version[j] - '0');
				++count;
				++j;
			}
			if (count >= 3 && count <= 4)
			{
				bool inKnown = false;
				for (uint32_t candidate : detection.knownTableBuilds)
					if (candidate == digits) inKnown = true;
				for (uint32_t candidate : detection.signatureDbBuilds)
					if (candidate == digits) inKnown = true;
				if (inKnown)
				{
					buildFromVersion = digits;
					break;
				}
			}
			i = j;
		}
		if (buildFromVersion) break;
	}
	detection.buildFromVersion = buildFromVersion;

	if (detection.buildFromName > 0)
	{
		detection.resolvedBuild = detection.buildFromName;
		detection.resolveSource = "filename";
	}
	else if (detection.buildFromVersion > 0)
	{
		detection.resolvedBuild = detection.buildFromVersion;
		detection.resolveSource = "version resource";
	}
	else
	{
		detection.resolvedBuild = 0;
		detection.resolveSource = "unknown";
	}
	g.detection = detection;
	g.exeLoaded = true;
	g.status = "Loaded " + path;
	g.statusError = false;
}

void RunScan()
{
	g.haveReport = false;
	if (!g.exeLoaded)
	{
		g.status = "Load an executable first.";
		g.statusError = true;
		return;
	}

	emf::ScanReport report;
	report.detection = g.detection;
	report.generatedUtc = NowUtcIso();

	const uint32_t build = g.buildOverridden && g.customBuild > 0
		? g.customBuild
		: (g.selectedBuild > 0 ? g.selectedBuild : g.detection.resolvedBuild);
	const emf::BuildDb* db = emf::FindBuildDb(g.sigDbs, build);
	report.signatureDbBuild = db ? db->build : 0;
	if (db)
	{
		for (const emf::Signature& signature : db->signatures)
			report.patternHits.push_back(emf::ScanFileForSignature(g.fileBytes, g.pe, signature));
	}
	report.knownTables = g.knownTables;
	g.report = report;
	g.haveReport = true;

	int found = 0;
	for (const emf::ScanHit& hit : report.patternHits)
		if (hit.found) ++found;
	std::ostringstream status;
	status << "Scan done: " << found << "/" << report.patternHits.size() << " signatures hit";
	if (!db)
		status << " (no signature db for build " << build << ")";
	g.status = status.str();
	g.statusError = false;
}

std::string BuildExportTxt(const emf::ScanReport& report)
{
	std::ostringstream out;
	out << "// FiveM Offset Dumper - build " << report.detection.resolvedBuild
		<< " (" << report.detection.resolveSource << ") - " << report.generatedUtc << "\n";
	out << "// module: GTAProcess.exe";
	if (report.signatureDbBuild > 0)
		out << " | signatures db: b" << report.signatureDbBuild;
	out << "\n";
	for (const emf::ScanHit& hit : report.patternHits)
	{
		if (hit.found)
			out << "{E(\"" << hit.name << "\") , " << Hex(hit.rva) << "},\n";
		else
			out << "// MISS: " << hit.name << " (" << hit.error << ")\n";
	}
	for (const emf::KnownBuildTable& table : report.knownTables)
	{
		if (table.build != report.detection.resolvedBuild) continue;
		out << "// KNOWN TABLE b" << table.build << ": ";
		for (size_t i = 0; i < table.fields.size(); ++i)
		{
			if (i) out << "; ";
			out << table.fields[i].field << "=" << Hex(table.fields[i].rva);
		}
		out << "\n";
	}
	return out.str();
}

std::string BuildExportJson(const emf::ScanReport& report)
{
	std::ostringstream out;
	out << "{\n";
	out << "  \"build\": " << report.detection.resolvedBuild << ",\n";
	out << "  \"resolveSource\": \"" << JsonEscape(report.detection.resolveSource) << "\",\n";
	out << "  \"exe\": \"" << JsonEscape(report.detection.exePath) << "\",\n";
	out << "  \"fileVersion\": \"" << JsonEscape(report.detection.fileVersion) << "\",\n";
	out << "  \"productVersion\": \"" << JsonEscape(report.detection.productVersion) << "\",\n";
	out << "  \"generatedUtc\": \"" << JsonEscape(report.generatedUtc) << "\",\n";
	out << "  \"signatureDbBuild\": " << report.signatureDbBuild << ",\n";
	out << "  \"patternScan\": [\n";
	bool first = true;
	for (const emf::ScanHit& hit : report.patternHits)
	{
		if (first) first = false;
		else out << ",\n";
		out << "    { \"name\": \"" << JsonEscape(hit.name) << "\", \"group\": \"" << JsonEscape(hit.group)
			<< "\", \"found\": " << (hit.found ? "true" : "false")
			<< ", \"rva\": " << (hit.found ? Hex(hit.rva) : "null")
			<< ", \"error\": \"" << JsonEscape(hit.error) << "\" }";
	}
	out << "\n  ],\n";
	out << "  \"knownOffsets\": {\n";
	first = true;
	for (const emf::KnownBuildTable& table : report.knownTables)
	{
		if (first) first = false;
		else out << ",\n";
		out << "    \"" << table.build << "\": { ";
		bool inner = true;
		for (const emf::KnownOffsetEntry& field : table.fields)
		{
			if (inner) inner = false;
			else out << ", ";
			out << "\"" << JsonEscape(field.field) << "\": " << Hex(field.rva);
		}
		out << " }";
	}
	out << "\n  }\n";
	out << "}\n";
	return out.str();
}

bool WriteFile(const std::string& path, const std::string& content)
{
	std::ofstream file(path, std::ios::binary);
	if (!file) return false;
	file.write(content.data(), static_cast<std::streamsize>(content.size()));
	return file.is_open();
}

std::string BrowseSave(const wchar_t* extension, const std::wstring& defaultName)
{
	wchar_t fileName[MAX_PATH] = {};
	std::wcscpy(fileName, defaultName.c_str());
	OPENFILENAMEW ofn{};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = nullptr;
	ofn.lpstrFilter = L"All files\0*.*\0";
	ofn.lpstrFile = fileName;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrDefExt = extension;
	ofn.Flags = OFN_OVERWRITEPROMPT;
	if (!::GetSaveFileNameW(&ofn)) return {};
	return ToUtf8(std::wstring(fileName));
}

void ApplyGoldBlackTheme()
{
	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	const ImVec4 gold(0.83f, 0.66f, 0.21f, 1.00f);
	const ImVec4 goldDim(0.52f, 0.40f, 0.12f, 1.00f);
	const ImVec4 bg(0.030f, 0.030f, 0.036f, 1.00f);
	const ImVec4 panel(0.055f, 0.055f, 0.065f, 1.00f);
	const ImVec4 text(0.93f, 0.90f, 0.82f, 1.00f);

	style.Colors[ImGuiCol_WindowBg] = bg;
	style.Colors[ImGuiCol_ChildBg] = panel;
	style.Colors[ImGuiCol_PopupBg] = bg;
	style.Colors[ImGuiCol_Border] = ImVec4(goldDim.x, goldDim.y, goldDim.z, 0.55f);
	style.Colors[ImGuiCol_FrameBg] = panel;
	style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(goldDim.x, goldDim.y, goldDim.z, 0.30f);
	style.Colors[ImGuiCol_FrameBgActive] = ImVec4(goldDim.x, goldDim.y, goldDim.z, 0.45f);
	style.Colors[ImGuiCol_TitleBg] = ImVec4(0.02f, 0.02f, 0.02f, 1.00f);
	style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.05f, 0.02f, 1.00f);
	style.Colors[ImGuiCol_Button] = ImVec4(0.10f, 0.09f, 0.06f, 1.00f);
	style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.32f, 0.25f, 0.09f, 1.00f);
	style.Colors[ImGuiCol_ButtonActive] = ImVec4(goldDim.x, goldDim.y, goldDim.z, 1.00f);
	style.Colors[ImGuiCol_Header] = ImVec4(goldDim.x, goldDim.y, goldDim.z, 0.35f);
	style.Colors[ImGuiCol_HeaderHovered] = ImVec4(gold.x, gold.y, gold.z, 0.30f);
	style.Colors[ImGuiCol_HeaderActive] = ImVec4(gold.x, gold.y, gold.z, 0.45f);
	style.Colors[ImGuiCol_CheckMark] = gold;
	style.Colors[ImGuiCol_SliderGrab] = gold;
	style.Colors[ImGuiCol_SliderGrabActive] = gold;
	style.Colors[ImGuiCol_Text] = text;
	style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.55f, 0.52f, 0.45f, 1.00f);
	style.Colors[ImGuiCol_ScrollbarBg] = bg;
	style.Colors[ImGuiCol_ScrollbarGrab] = goldDim;
	style.Colors[ImGuiCol_ScrollbarGrabHovered] = gold;
	style.Colors[ImGuiCol_ScrollbarGrabActive] = gold;
	style.ScrollbarSize = 14.0f;
	style.WindowBorderSize = 1.0f;
	style.FrameRounding = 4.0f;
	style.WindowRounding = 6.0f;
	style.ItemSpacing = ImVec2(10.0f, 8.0f);
}

void DrawDetectionPanel()
{
	ImGui::BeginChild("##detection", ImVec2(0, 0), true);
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
	ImGui::TextDisabled("GAME VERSION DETECTED");
	ImGui::PopStyleColor();

	ImGui::Separator();

	const uint32_t build = g.detection.resolvedBuild;
	if (build > 0)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
		ImGui::Text("b%u", build);
		ImGui::PopStyleColor();
	}
	else
	{
		ImGui::TextDisabled("UNKNOWN");
	}

	ImGui::TextDisabled("exe: %s", g.detection.exePath.empty() ? "(none)" : g.detection.exePath.c_str());
	ImGui::TextDisabled("version: %s / %s",
		g.detection.fileVersion.empty() ? "-" : g.detection.fileVersion.c_str(),
		g.detection.productVersion.empty() ? "-" : g.detection.productVersion.c_str());
	ImGui::TextDisabled("source: %s", g.detection.resolveSource.c_str());

	std::string coverage = "signature dbs: ";
	if (g.detection.signatureDbBuilds.empty()) coverage += "(none)";
	for (uint32_t candidate : g.detection.signatureDbBuilds) coverage += "b" + std::to_string(candidate) + " ";
	coverage += "| known tables: ";
	if (g.detection.knownTableBuilds.empty()) coverage += "(none)";
	for (uint32_t candidate : g.detection.knownTableBuilds) coverage += "b" + std::to_string(candidate) + " ";
	ImGui::TextDisabled("%s", coverage.c_str());
	ImGui::EndChild();
}

void DrawControls()
{
	if (ImGui::Button("Browse exe..."))
	{
		wchar_t fileName[MAX_PATH] = {};
		OPENFILENAMEW ofn{};
		ofn.lStructSize = sizeof(ofn);
		ofn.lpstrFilter = L"Executables\0*.exe\0All files\0*.*\0";
		ofn.lpstrFile = fileName;
		ofn.nMaxFile = MAX_PATH;
		if (::GetOpenFileNameW(&ofn))
			LoadExe(ToUtf8(std::wstring(fileName)));
	}
	ImGui::SameLine();
	if (ImGui::Button("Auto-detect"))
	{
		const std::vector<std::string> candidates = emf::FindCandidateGameExes();
		if (candidates.empty())
		{
			g.status = "No FiveM GTAProcess exe found in common paths.";
			g.statusError = true;
		}
		else
		{
			LoadExe(candidates.front());
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Scan patterns"))
		RunScan();

	ImGui::SameLine();
	const bool canExport = g.haveReport;
	if (canExport && ImGui::Button("Export .txt"))
	{
		const std::string path = BrowseSave(L".txt", ToWide("C:\\Offs\\b" + ResolveBuild() + ".txt"));
		if (!path.empty())
		{
			const bool ok = WriteFile(path, BuildExportTxt(g.report));
			g.status = ok ? "Saved " + path : "Failed to save " + path;
			g.statusError = !ok;
		}
	}

	if (canExport)
	{
		ImGui::SameLine();
		if (ImGui::Button("Export .json"))
		{
			const std::string path = BrowseSave(L".json", ToWide("C:\\Offs\\b" + ResolveBuild() + ".json"));
			if (!path.empty())
			{
				const bool ok = WriteFile(path, BuildExportJson(g.report));
				g.status = ok ? "Saved " + path : "Failed to save " + path;
				g.statusError = !ok;
			}
		}
	}

	ImGui::SameLine();
	ImGui::SetNextItemWidth(140.0f);
	std::string buildLabel = g.selectedBuild > 0 ? ("b" + std::to_string(g.selectedBuild)) : "auto";
	if (g.buildOverridden) buildLabel = "custom b" + std::to_string(g.customBuild);
	if (ImGui::BeginCombo("##build", buildLabel.c_str()))
	{
		if (ImGui::Selectable("auto", g.selectedBuild == 0 && !g.buildOverridden))
		{
			g.selectedBuild = 0;
			g.buildOverridden = false;
		}
		for (uint32_t candidate : g.detection.knownTableBuilds)
		{
			const std::string label = "b" + std::to_string(candidate);
			if (ImGui::Selectable(label.c_str(), g.selectedBuild == candidate && !g.buildOverridden))
			{
				g.selectedBuild = candidate;
				g.buildOverridden = false;
			}
		}
		for (uint32_t candidate : g.detection.signatureDbBuilds)
		{
			bool duplicate = false;
			for (uint32_t existing : g.detection.knownTableBuilds)
				if (existing == candidate) duplicate = true;
			if (duplicate) continue;
			const std::string label = "b" + std::to_string(candidate) + " (sigs)";
			if (ImGui::Selectable(label.c_str(), g.selectedBuild == candidate && !g.buildOverridden))
			{
				g.selectedBuild = candidate;
				g.buildOverridden = false;
			}
		}
		ImGui::EndCombo();
	}

	ImGui::SameLine();
	ImGui::SetNextItemWidth(90.0f);
	ImGui::InputText("##custombuild", g.customBuildText, IM_ARRAYSIZE(g.customBuildText),
		ImGuiInputTextFlags_CharsDecimal);
	ImGui::SameLine();
	if (ImGui::Button("Use custom"))
	{
		g.customBuild = g.customBuildText[0] == '\0'
			? 0
			: static_cast<uint32_t>(std::strtoul(g.customBuildText, nullptr, 10));
		g.buildOverridden = g.customBuild > 0;
	}
}

void DrawResults()
{
	ImGui::BeginChild("##results", ImVec2(0, 0), true);

	if (!g.haveReport)
	{
		ImGui::TextDisabled("No scan yet. Load an exe and press \"Scan patterns\".");
		ImGui::EndChild();
		return;
	}

	ImGui::TextDisabled("build %s | %s | %s", ResolveBuild().c_str(),
		g.report.signatureDbBuild > 0 ? ("signatures b" + std::to_string(g.report.signatureDbBuild)).c_str() : "no signature db",
		g.report.generatedUtc.c_str());
	ImGui::Separator();

	int found = 0;
	for (const emf::ScanHit& hit : g.report.patternHits)
	{
		if (hit.found) ++found;
		if (hit.found)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
			ImGui::Text("[hit]  %-32s %-8s %s", hit.name.c_str(), hit.group.c_str(), Hex(hit.rva).c_str());
			ImGui::PopStyleColor();
		}
		else
		{
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.30f, 0.30f, 1.0f));
			ImGui::Text("[miss] %-32s %-8s %s", hit.name.c_str(), hit.group.c_str(), hit.error.c_str());
			ImGui::PopStyleColor();
		}
	}

	ImGui::Separator();
	const emf::KnownBuildTable* known = emf::FindKnownTable(g.report.knownTables, g.detection.resolvedBuild);
	if (known)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
		ImGui::Text("known table b%u (%zu fields)", known->build, known->fields.size());
		ImGui::PopStyleColor();
		for (const emf::KnownOffsetEntry& field : known->fields)
			ImGui::TextDisabled("  %-24s %s", field.field.c_str(), Hex(field.rva).c_str());
	}
	else if (g.detection.resolvedBuild > 0)
	{
		ImGui::TextDisabled("no known table for b%u", g.detection.resolvedBuild);
	}

	ImGui::EndChild();
	(void)found;
}

LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
		return true;
	return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

bool CreateDeviceAndSwapChain(HWND hwnd, int width, int height,
	ID3D11Device** device, ID3D11DeviceContext** context,
	IDXGISwapChain** swapChain, IDXGIFactory** factory, ID3D11RenderTargetView** renderView)
{
	if (FAILED(::CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void**>(factory))))
		return false;
	UINT flags = 0;
	if (FAILED(::D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0,
		D3D11_SDK_VERSION, device, nullptr, context)))
		return false;

	DXGI_SWAP_CHAIN_DESC desc{};
	desc.BufferDesc.Width = static_cast<UINT>(width);
	desc.BufferDesc.Height = static_cast<UINT>(height);
	desc.BufferDesc.RefreshRate.Numerator = 60;
	desc.BufferDesc.RefreshRate.Denominator = 1;
	desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
	desc.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.BufferCount = 2;
	desc.OutputWindow = hwnd;
	desc.Windowed = TRUE;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
	if (FAILED((*factory)->CreateSwapChain(*device, &desc, swapChain)))
		return false;

	ID3D11Texture2D* backBuffer = nullptr;
	if (FAILED((*swapChain)->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))))
		return false;
	if (FAILED((*device)->CreateRenderTargetView(backBuffer, nullptr, renderView)))
	{
		backBuffer->Release();
		return false;
	}
	backBuffer->Release();
	return true;
}

void RunGuiLoop()
{
	::SetProcessDPIAware();

	WNDCLASSW wc{};
	wc.lpfnWndProc = MainWndProc;
	wc.hInstance = ::GetModuleHandleW(nullptr);
	wc.hCursor = ::LoadCursor(nullptr, IDC_ARROW);
	wc.hbrBackground = reinterpret_cast<HBRUSH>(::CreateSolidBrush(RGB(8, 8, 10)));
	wc.lpszClassName = L"FiveMOffsetDumperWindow";
	::RegisterClassW(&wc);

	RECT rect{ 0, 0, 1180, 760 };
	::AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
	const HWND hwnd = ::CreateWindowExW(0, wc.lpszClassName, L"FiveM Offset Dumper",
		WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
		rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, wc.hInstance, nullptr);
	if (!hwnd) return;

	IDXGIFactory* factory = nullptr;
	ID3D11Device* device = nullptr;
	ID3D11DeviceContext* context = nullptr;
	IDXGISwapChain* swapChain = nullptr;
	ID3D11RenderTargetView* renderView = nullptr;
	if (!CreateDeviceAndSwapChain(hwnd, 1180, 760, &device, &context, &swapChain, &factory, &renderView))
	{
		::MessageBoxW(hwnd, L"Failed to create D3D11 device/swap chain.", L"FiveM Offset Dumper", MB_OK | MB_ICONERROR);
		return;
	}

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ApplyGoldBlackTheme();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	ImGui_ImplWin32_Init(hwnd);
	ImGui_ImplDX11_Init(device, context);

	::ShowWindow(hwnd, SW_SHOW);
	::UpdateWindow(hwnd);

	bool running = true;
	while (running)
	{
		MSG message;
		while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT)
			{
				running = false;
				break;
			}
			if (message.message == WM_SIZE && swapChain)
			{
				RECT client{};
				::GetClientRect(message.hwnd, &client);
				const UINT width = static_cast<UINT>((std::max)(1L, static_cast<long>(client.right)));
				const UINT height = static_cast<UINT>((std::max)(1L, static_cast<long>(client.bottom)));
				renderView->Release();
				renderView = nullptr;
				if (SUCCEEDED(swapChain->ResizeBuffers(2, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0)))
				{
					ID3D11Texture2D* backBuffer = nullptr;
					if (SUCCEEDED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))))
					{
						device->CreateRenderTargetView(backBuffer, nullptr, &renderView);
						backBuffer->Release();
					}
				}
				if (!renderView)
				{
					running = false;
					break;
				}
			}
			::TranslateMessage(&message);
			::DispatchMessageW(&message);
		}
		if (!running) break;

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		{
			const ImVec2 display = ImGui::GetIO().DisplaySize;
			ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
			ImGui::SetNextWindowSize(display);
			ImGui::Begin("##root", nullptr,
				ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);

			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
			ImGui::Text("FIVEM OFFSET DUMPER");
			ImGui::PopStyleColor();
			ImGui::SameLine(700.0f);
			ImGui::TextDisabled("black & gold build");

			DrawDetectionPanel();
			DrawControls();

			ImGui::BeginChild("##body", ImVec2(0, 0), true);
			DrawResults();
			ImGui::EndChild();

			ImGui::Separator();
			if (!g.status.empty())
			{
				if (g.statusError)
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.90f, 0.45f, 0.45f, 1.0f));
				else
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.83f, 0.66f, 0.21f, 1.0f));
				ImGui::TextUnformatted(g.status.c_str());
				ImGui::PopStyleColor();
			}

			ImGui::End();
		}

		ImGui::Render();
		const float black[4] = { 0.03f, 0.03f, 0.036f, 1.0f };
		context->OMSetRenderTargets(1, &renderView, nullptr);
		context->ClearRenderTargetView(renderView, black);
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
		swapChain->Present(1, 0);
	}

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	if (renderView) renderView->Release();
	if (swapChain) swapChain->Release();
	if (context) context->Release();
	if (device) device->Release();
	if (factory) factory->Release();
	::DestroyWindow(hwnd);
	::UnregisterClassW(wc.lpszClassName, wc.hInstance);
}

int RunSelfTest();

int RunCli(int argc, char** argv)
{
	std::string exePath;
	uint32_t buildOverride = 0;
	std::string txtPath;
	std::string jsonPath;
	bool listBuilds = false;
	bool selfTest = false;

	for (int i = 1; i < argc; ++i)
	{
		const std::string arg = argv[i];
		auto next = [&](const char* name) -> std::string
		{
			if (i + 1 >= argc)
			{
				std::fprintf(stderr, "missing value for %s\n", name);
				std::exit(2);
			}
			return argv[++i];
		};
		if (arg == "--exe") exePath = next("--exe");
		else if (arg == "--build") buildOverride = static_cast<uint32_t>(std::strtoul(next("--build").c_str(), nullptr, 10));
		else if (arg == "--txt") txtPath = next("--txt");
		else if (arg == "--json") jsonPath = next("--json");
		else if (arg == "--list-builds") listBuilds = true;
		else if (arg == "--selftest") selfTest = true;
		else if (arg == "--help" || arg == "-h")
		{
			std::printf("FiveM Offset Dumper\n"
				"  --exe <path>        scan this PE file (FiveM GTAProcess exe)\n"
				"  --build <n>         override detected build\n"
				"  --txt <path>        write legacy E() offsets file\n"
				"  --json <path>       write structured JSON report\n"
				"  --list-builds       list embedded signature/known-table builds\n"
				"  --selftest          run internal tests\n"
				"  (no args)           open GUI\n");
			return 0;
		}
		else
		{
			std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
			return 2;
		}
	}

	std::string dbError;
	std::string knownError;
	LoadSignatureDb(g.sigDbs, dbError);
	LoadKnownOffsets(g.knownTables, g.knownCurrentBuild, knownError);

	if (selfTest) return RunSelfTest();

	if (listBuilds)
	{
		std::printf("signature dbs:");
		for (const emf::BuildDb& db : g.sigDbs) std::printf(" b%u(%zu sigs)", db.build, db.signatures.size());
		std::printf("\nknown tables:");
		for (const emf::KnownBuildTable& table : g.knownTables) std::printf(" b%u(%zu fields)", table.build, table.fields.size());
		std::printf("\n");
		return 0;
	}

	if (exePath.empty())
	{
		std::fprintf(stderr, "--exe is required for CLI mode\n");
		return 2;
	}

	if (!dbError.empty()) std::fprintf(stderr, "sig db: %s\n", dbError.c_str());
	if (!knownError.empty()) std::fprintf(stderr, "known db: %s\n", knownError.c_str());

	LoadExe(exePath);
	if (!g.exeLoaded)
	{
		std::fprintf(stderr, "%s\n", g.status.c_str());
		return 1;
	}
	if (buildOverride > 0)
	{
		g.customBuild = buildOverride;
		g.buildOverridden = true;
		g.detection.resolvedBuild = buildOverride;
		g.detection.resolveSource = "cli override";
	}

	RunScan();
	if (!g.haveReport)
	{
		std::fprintf(stderr, "%s\n", g.status.c_str());
		return 1;
	}

	const std::string txt = BuildExportTxt(g.report);
	const std::string json = BuildExportJson(g.report);
	if (!txtPath.empty() && !WriteFile(txtPath, txt))
	{
		std::fprintf(stderr, "failed to write %s\n", txtPath.c_str());
		return 1;
	}
	if (!jsonPath.empty() && !WriteFile(jsonPath, json))
	{
		std::fprintf(stderr, "failed to write %s\n", jsonPath.c_str());
		return 1;
	}
	std::printf("%s", txt.c_str());
	int found = 0;
	for (const emf::ScanHit& hit : g.report.patternHits)
		if (hit.found) ++found;
	std::printf("\n-- %d/%d signatures hit for build %s --\n", found, static_cast<int>(g.report.patternHits.size()),
		ResolveBuild().c_str());
	return 0;
}

int RunSelfTest()
{
	int failures = 0;
	auto check = [&](bool condition, const char* name)
	{
		std::printf("[%s] %s\n", condition ? "PASS" : "FAIL", name);
		if (!condition) ++failures;
	};

	{
		const std::vector<int> parsed = emf::ParsePattern("48 8B 05 ? ? ? ? 48 8B");
		check(parsed.size() == 8 && parsed[0] == 0x48 && parsed[1] == 0x8B && parsed[2] == 0x05
			&& parsed[3] == -1 && parsed[6] == -1 && parsed[7] == 0x48, "ParsePattern spaces+wildcards");
		const std::vector<int> tight = emf::ParsePattern("48??05");
		check(tight.size() == 3 && tight[1] == -1 && tight[2] == 0x05, "ParsePattern tight ??");
		check(emf::ParsePattern("zz").empty(), "ParsePattern rejects garbage");
	}

	{
		std::vector<uint8_t> file(0x600, 0x00);
		file[0] = 'M'; file[1] = 'Z';
		const uint32_t lfanew = 0x80;
		std::memcpy(&file[0x3C], &lfanew, 4);
		std::memcpy(&file[lfanew], "PE\0\0", 4);
		const uint16_t machine = 0x8664;
		std::memcpy(&file[lfanew + 4], &machine, 2);
		const uint16_t sections = 1;
		std::memcpy(&file[lfanew + 6], &sections, 2);
		const uint16_t optionalSize = 240;
		std::memcpy(&file[lfanew + 20], &optionalSize, 2);
		const uint16_t magic = 0x20B;
		std::memcpy(&file[lfanew + 24], &magic, 2);
		const uint32_t sectionAlignment = 0x1000;
		const uint32_t fileAlignment = 0x200;
		std::memcpy(&file[lfanew + 24 + 16], &sectionAlignment, 4);
		std::memcpy(&file[lfanew + 24 + 20], &fileAlignment, 4);
		const uint64_t imageBase = 0x140000000;
		std::memcpy(&file[lfanew + 24 + 24], &imageBase, 8);

		const size_t table = lfanew + 24 + optionalSize;
		std::memcpy(&file[table], ".text", 5);
		const uint32_t virtualSize = 0x400;
		const uint32_t virtualAddress = 0x1000;
		const uint32_t rawDataSize = 0x400;
		const uint32_t rawDataOffset = 0x200;
		const uint32_t characteristics = 0x60000020;
		std::memcpy(&file[table + 8], &virtualSize, 4);
		std::memcpy(&file[table + 12], &virtualAddress, 4);
		std::memcpy(&file[table + 16], &rawDataSize, 4);
		std::memcpy(&file[table + 20], &rawDataOffset, 4);
		std::memcpy(&file[table + 36], &characteristics, 4);

		const uint8_t patternBytes[9] = { 0x48, 0x8B, 0x05, 0x00, 0x01, 0x00, 0x00, 0x90, 0x90 };
		std::memcpy(&file[0x210], patternBytes, 9);
		std::memcpy(&file[0x310], patternBytes, 9);

		emf::PeInfo info;
		std::string error;
		check(emf::ParsePeFile(file, info, error), "ParsePeFile synthetic");

		emf::Signature ripSig;
		ripSig.name = "TestRip";
		ripSig.group = "test";
		ripSig.rip = true;
		ripSig.pattern = "48 8B 05 ? ? ? ? 90 90";
		const emf::ScanHit ripHit = emf::ScanFileForSignature(file, info, ripSig);
		check(ripHit.found && ripHit.totalHits == 2 && ripHit.rva == 0x1117, "ScanFileForSignature rip resolve");

		emf::Signature plainSig = ripSig;
		plainSig.rip = false;
		const emf::ScanHit plainHit = emf::ScanFileForSignature(file, info, plainSig);
		check(plainHit.found && plainHit.rva == 0x1010, "ScanFileForSignature plain rva");

		emf::Signature missSig = plainSig;
		missSig.pattern = "11 22 33 44";
		check(!emf::ScanFileForSignature(file, info, missSig).found, "ScanFileForSignature miss");
	}

	{
		std::string error;
		check(emf::LoadSignatureDb(g.sigDbs, error), "LoadSignatureDb embedded");
		const emf::BuildDb* db = emf::FindBuildDb(g.sigDbs, 2372);
		check(db && db->signatures.size() == 28, "signature db b2372 has 28 entries");
		check(emf::LoadKnownOffsets(g.knownTables, g.knownCurrentBuild, error), "LoadKnownOffsets embedded");
		check(g.knownTables.size() == 6, "known tables count == 6");
		auto findField = [](const emf::KnownBuildTable* table, const char* name) -> uint64_t
		{
			if (!table) return 0;
			for (const emf::KnownOffsetEntry& field : table->fields)
			{
				if (field.field == name) return field.rva;
			}
			return 0;
		};
		const emf::KnownBuildTable* table2802 = emf::FindKnownTable(g.knownTables, 2802);
		check(table2802 && table2802->fields.size() == 17, "known table b2802 has 17 fields");
		check(findField(emf::FindKnownTable(g.knownTables, 3751), "engine.World") == 0x2603908, "b3751 engine.World");
		check(findField(emf::FindKnownTable(g.knownTables, 3788), "funcs.get_bone_pos") == 0x35EA84, "b3788 funcs.get_bone_pos");
		check(findField(emf::FindKnownTable(g.knownTables, 3258), "world") != 0
			&& findField(emf::FindKnownTable(g.knownTables, 3258), "engine.World") == 0x25B14B0,
			"b3258 merged flat+ext");
		if (table2802)
		{
			for (const emf::KnownOffsetEntry& field : table2802->fields)
			{
				if (field.field == "world")
				{
					check(field.rva == 0x1F5B820, "known world rva b2802");
					break;
				}
			}
		}
	}

	{
		check(emf::DetectBuildFromFileName("C:\\x\\FiveM_b2372_GTAProcess.exe") == 2372, "DetectBuild b2372");
		check(emf::DetectBuildFromFileName("C:\\x\\FiveM_b3095_GTAProcess.exe") == 3095, "DetectBuild b3095");
		check(emf::DetectBuildFromFileName("C:\\x\\GTAProcess.exe") == 0, "DetectBuild none");
	}

	{
		std::string fileVersion;
		std::string productVersion;
		std::string error;
		const char* candidates[] = { "C:\\Windows\\System32\\kernel32.dll", "C:\\Windows\\System32\\user32.dll" };
		bool ran = false;
		for (const char* candidate : candidates)
		{
			std::ifstream file(candidate, std::ios::binary);
			if (!file) continue;
			std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			file.close();
			ran = true;
			check(emf::ReadVersionResource(bytes, fileVersion, productVersion, error),
				std::string("ReadVersionResource ").append(candidate).c_str());
			check(!fileVersion.empty() || !productVersion.empty(), "version strings non-empty");
			break;
		}
		if (!ran) std::printf("[SKIP] version resource (no system dll found)\n");
	}

	std::printf("\nselftest: %d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int show)
{
	(void)instance;
	(void)previous;
	(void)show;

	int argc = 0;
	wchar_t** arguments = ::CommandLineToArgvW(commandLine, &argc);
	if (!arguments)
	{
		RunGuiLoop();
		return 0;
	}

	bool cli = false;
	for (int i = 1; i < argc; ++i)
	{
		const wchar_t* argument = arguments[i];
		if (argument[0] == L'-' || argument[0] == L'/')
		{
			cli = true;
			break;
		}
	}

	int result = 0;
	if (cli)
	{
		if (!::AttachConsole(ATTACH_PARENT_PROCESS))
			::AllocConsole();
		FILE* consoleStream = nullptr;
		::freopen_s(&consoleStream, "CONOUT$", "w", stdout);
		::freopen_s(&consoleStream, "CONOUT$", "w", stderr);
		std::vector<char*> narrow;
		narrow.reserve(static_cast<size_t>(argc));
		std::vector<std::string> storage;
		storage.reserve(static_cast<size_t>(argc));
		for (int i = 0; i < argc; ++i)
		{
			storage.push_back(ToUtf8(std::wstring(arguments[i])));
			narrow.push_back(storage.back().data());
		}
		result = RunCli(argc, narrow.data());
		if (::GetConsoleWindow()) ::FreeConsole();
	}
	else
	{
		RunGuiLoop();
	}
	::LocalFree(arguments);
	return result;
}