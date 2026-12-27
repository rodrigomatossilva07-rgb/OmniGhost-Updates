#include "emf_common.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace emf
{
namespace
{

constexpr uint16_t kDosSignature = 0x5A4D;
constexpr uint32_t kPeSignature = 0x00004550;
constexpr uint16_t kMachineX64 = 0x8664;
constexpr uint16_t kMachineI386 = 0x014C;
constexpr uint16_t kMagicPe32 = 0x10B;
constexpr uint16_t kMagicPe32Plus = 0x20B;
constexpr uint32_t kSectionExecute = 0x20000000;
constexpr uint32_t kSubDirectoryMask = 0x7FFFFFFF;
constexpr uint32_t kRtVersion = 16;

bool ReadU16(const std::vector<uint8_t>& file, size_t offset, uint16_t& out)
{
	if (offset + 2 > file.size()) return false;
	out = static_cast<uint16_t>(file[offset]) | static_cast<uint16_t>(file[offset + 1] << 8);
	return true;
}

bool ReadU32(const std::vector<uint8_t>& file, size_t offset, uint32_t& out)
{
	if (offset + 4 > file.size()) return false;
	out = static_cast<uint32_t>(file[offset])
		| (static_cast<uint32_t>(file[offset + 1]) << 8)
		| (static_cast<uint32_t>(file[offset + 2]) << 16)
		| (static_cast<uint32_t>(file[offset + 3]) << 24);
	return true;
}

bool ReadU64(const std::vector<uint8_t>& file, size_t offset, uint64_t& out)
{
	if (offset + 8 > file.size()) return false;
	uint32_t low = 0;
	uint32_t high = 0;
	if (!ReadU32(file, offset, low) || !ReadU32(file, offset + 4, high)) return false;
	out = static_cast<uint64_t>(low) | (static_cast<uint64_t>(high) << 32);
	return true;
}

std::string WideToUtf8(const wchar_t* text)
{
	if (!text) return {};
	const int length = ::WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
	if (length <= 0) return {};
	std::string out(static_cast<size_t>(length), '\0');
	::WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), length, nullptr, nullptr);
	out.pop_back();
	return out;
}

std::wstring ReadWideKey(const std::vector<uint8_t>& data, size_t offset, size_t end)
{
	std::wstring key;
	while (offset + 1 < end)
	{
		const uint16_t ch = static_cast<uint16_t>(data[offset]) | (static_cast<uint16_t>(data[offset + 1]) << 8);
		if (ch == 0) break;
		key.push_back(static_cast<wchar_t>(ch));
		offset += 2;
	}
	return key;
}

std::wstring ReadWideValue(const std::vector<uint8_t>& data, size_t offset, uint16_t valueLength, size_t end)
{
	std::wstring raw;
	if (offset + static_cast<size_t>(valueLength) * 2 > end) return raw;
	for (uint16_t i = 0; i < valueLength; ++i)
	{
		const uint16_t ch = static_cast<uint16_t>(data[offset + i * 2])
			| (static_cast<uint16_t>(data[offset + i * 2 + 1]) << 8);
		if (ch == 0) break;
		raw.push_back(static_cast<wchar_t>(ch));
	}
	return raw;
}

bool WalkVersionChildren(const std::vector<uint8_t>& data, size_t offset, size_t end,
	std::string& fileVersion, std::string& productVersion)
{
	bool found = false;
	size_t pos = offset;
	while (pos + 6 <= end)
	{
		uint16_t length = 0;
		uint16_t valueLength = 0;
		uint16_t type = 0;
		if (!ReadU16(data, pos, length) || !ReadU16(data, pos + 2, valueLength) || !ReadU16(data, pos + 4, type))
			break;
		if (length < 6 || pos + length > end) break;

		size_t keyOffset = pos + 6;
		const std::wstring key = ReadWideKey(data, keyOffset, pos + length);
		while (keyOffset % 2 != 0) keyOffset += 1;
		keyOffset += 2;

		if (type == 1 && valueLength > 0)
		{
			if (key == L"FileVersion")
			{
				fileVersion = WideToUtf8(ReadWideValue(data, keyOffset, valueLength, pos + length).c_str());
				found = true;
			}
			else if (key == L"ProductVersion")
			{
				productVersion = WideToUtf8(ReadWideValue(data, keyOffset, valueLength, pos + length).c_str());
				found = true;
			}
		}
		else if (type == 0)
		{
			WalkVersionChildren(data, keyOffset, pos + length, fileVersion, productVersion);
		}

		pos += (length + 1) & static_cast<size_t>(~1u);
		if (pos <= offset) break;
	}
	return found;
}

bool RvaToSectionOffset(const PeInfo& info, uint32_t rva, size_t& fileOffset)
{
	for (const PeSection& section : info.sections)
	{
		const uint32_t start = section.virtualAddress;
		const uint32_t span = (std::max)(section.virtualSize, section.rawDataSize);
		if (rva >= start && rva < start + span)
		{
			const uint64_t delta = static_cast<uint64_t>(rva) - start;
			if (delta >= section.rawDataSize) return false;
			fileOffset = section.rawDataOffset + static_cast<size_t>(delta);
			return true;
		}
	}
	return false;
}

using DirectoryEntry = std::pair<uint32_t, uint32_t>;

}

std::vector<int> ParsePattern(const std::string& pattern)
{
	std::vector<int> bytes;
	size_t i = 0;
	while (i < pattern.size())
	{
		const char c = pattern[i];
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			++i;
			continue;
		}
		if (c == '?')
		{
			++i;
			if (i < pattern.size() && pattern[i] == '?') ++i;
			bytes.push_back(-1);
			continue;
		}
		if (!std::isxdigit(static_cast<unsigned char>(c)) || i + 1 >= pattern.size()
			|| !std::isxdigit(static_cast<unsigned char>(pattern[i + 1])))
		{
			bytes.clear();
			return bytes;
		}
		const char hex[3] = { pattern[i], pattern[i + 1], '\0' };
		bytes.push_back(static_cast<int>(std::strtol(hex, nullptr, 16)));
		i += 2;
	}
	return bytes;
}

bool ParsePeFile(const std::vector<uint8_t>& file, PeInfo& info, std::string& error)
{
	if (file.size() < 0x40)
	{
		error = "file too small for a DOS header";
		return false;
	}
	uint16_t dos = 0;
	if (!ReadU16(file, 0, dos) || dos != kDosSignature)
	{
		error = "missing MZ signature";
		return false;
	}
	uint32_t lfanew = 0;
	if (!ReadU32(file, 0x3C, lfanew) || lfanew + 0x118 > file.size())
	{
		error = "invalid e_lfanew";
		return false;
	}
	uint32_t pe = 0;
	if (!ReadU32(file, lfanew, pe) || pe != kPeSignature)
	{
		error = "missing PE signature";
		return false;
	}
	uint16_t machine = 0;
	uint16_t sections = 0;
	uint16_t optionalSize = 0;
	if (!ReadU16(file, lfanew + 4, machine) || !ReadU16(file, lfanew + 6, sections)
		|| !ReadU16(file, lfanew + 20, optionalSize))
	{
		error = "truncated COFF header";
		return false;
	}
	if (machine != kMachineX64 && machine != kMachineI386)
	{
		error = "unsupported machine type";
		return false;
	}
	const size_t optional = lfanew + 24;
	uint16_t magic = 0;
	if (!ReadU16(file, optional, magic) || (magic != kMagicPe32 && magic != kMagicPe32Plus))
	{
		error = "unsupported optional header magic";
		return false;
	}
	uint32_t sectionAlignment = 0;
	uint32_t fileAlignment = 0;
	uint64_t imageBase = 0;
	if (magic == kMagicPe32Plus)
	{
		if (!ReadU32(file, optional + 16, sectionAlignment) || !ReadU32(file, optional + 20, fileAlignment)
			|| !ReadU64(file, optional + 24, imageBase))
		{
			error = "truncated PE32+ optional header";
			return false;
		}
	}
	else
	{
		uint32_t base32 = 0;
		if (!ReadU32(file, optional + 16, sectionAlignment) || !ReadU32(file, optional + 20, fileAlignment)
			|| !ReadU32(file, optional + 28, base32))
		{
			error = "truncated PE32 optional header";
			return false;
		}
		imageBase = base32;
	}
	if (sectionAlignment == 0 || fileAlignment == 0)
	{
		error = "zero alignment values";
		return false;
	}

	const size_t table = optional + optionalSize;
	info.machine = machine;
	info.imageBase = imageBase;
	info.sectionAlignment = sectionAlignment;
	info.fileAlignment = fileAlignment;
	info.sections.clear();
	info.sections.reserve(sections);
	for (uint16_t i = 0; i < sections; ++i)
	{
		const size_t entry = table + static_cast<size_t>(i) * 40;
		if (entry + 40 > file.size())
		{
			error = "truncated section table";
			return false;
		}
		PeSection section;
		char name[9] = {};
		std::memcpy(name, &file[entry], 8);
		name[8] = '\0';
		section.name = name;
		uint32_t virtualSize = 0;
		uint32_t virtualAddress = 0;
		uint32_t rawDataSize = 0;
		uint32_t rawDataOffset = 0;
		uint32_t characteristics = 0;
		if (!ReadU32(file, entry + 8, virtualSize) || !ReadU32(file, entry + 12, virtualAddress)
			|| !ReadU32(file, entry + 16, rawDataSize) || !ReadU32(file, entry + 20, rawDataOffset)
			|| !ReadU32(file, entry + 36, characteristics))
		{
			error = "truncated section entry";
			return false;
		}
		section.virtualSize = virtualSize;
		section.virtualAddress = virtualAddress;
		section.rawDataSize = rawDataSize;
		section.rawDataOffset = rawDataOffset;
		section.characteristics = characteristics;
		info.sections.push_back(std::move(section));
	}
	if (info.sections.empty())
	{
		error = "no sections";
		return false;
	}
	error.clear();
	return true;
}

bool FileOffsetToRva(const PeInfo& info, uint64_t fileOffset, uint64_t& rva, std::string& error)
{
	for (const PeSection& section : info.sections)
	{
		if (fileOffset >= section.rawDataOffset
			&& fileOffset < section.rawDataOffset + (std::max)(section.rawDataSize, section.virtualSize))
		{
			const uint64_t delta = fileOffset - section.rawDataOffset;
			rva = section.virtualAddress + delta;
			error.clear();
			return true;
		}
	}
	rva = 0;
	error = "file offset outside any section";
	return false;
}

ScanHit ScanFileForSignature(const std::vector<uint8_t>& file, const PeInfo& info, const Signature& signature)
{
	ScanHit hit;
	hit.name = signature.name;
	hit.group = signature.group;
	hit.rip = signature.rip;

	const std::vector<int> pattern = ParsePattern(signature.pattern);
	if (pattern.empty())
	{
		hit.error = "invalid pattern";
		return hit;
	}
	const size_t patternSize = pattern.size();

	for (const PeSection& section : info.sections)
	{
		if ((section.characteristics & kSectionExecute) == 0) continue;
		const size_t start = section.rawDataOffset;
		if (start >= file.size()) continue;
		const size_t available = (std::min<size_t>)(section.rawDataSize, file.size() - start);
		if (available < patternSize) continue;

		for (size_t i = start; i + patternSize <= start + available; ++i)
		{
			bool match = true;
			for (size_t j = 0; j < patternSize; ++j)
			{
				const int expected = pattern[j];
				if (expected >= 0 && file[i + j] != static_cast<uint8_t>(expected))
				{
					match = false;
					break;
				}
			}
			if (!match) continue;

			++hit.totalHits;
			if (hit.found) continue;

			uint64_t sectionRva = 0;
			std::string mapError;
			if (!FileOffsetToRva(info, i, sectionRva, mapError))
			{
				hit.error = mapError;
				return hit;
			}
			hit.fileOffset = i;
			hit.rva = sectionRva;
			if (signature.rip)
			{
				if (i + 7 > start + available)
				{
					hit.error = "rip displacement outside section";
					return hit;
				}
				int32_t displacement = 0;
				std::memcpy(&displacement, &file[i + 3], sizeof(displacement));
				hit.rva = static_cast<uint64_t>(static_cast<int64_t>(sectionRva) + displacement + 7);
			}
			hit.found = true;
			hit.error.clear();
		}
	}

	if (!hit.found)
		hit.error = "signature not found";
	return hit;
}

uint32_t DetectBuildFromFileName(const std::string& path)
{
	const size_t slash = path.find_last_of("\\/");
	const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);

	size_t i = 0;
	while (i < name.size())
	{
		if (name[i] == 'b' || name[i] == 'B')
		{
			const bool boundaryBefore = i == 0 || name[i - 1] == '_' || name[i - 1] == '-';
			size_t j = i + 1;
			uint32_t digits = 0;
			int count = 0;
			while (j < name.size() && std::isdigit(static_cast<unsigned char>(name[j])))
			{
				digits = digits * 10 + static_cast<uint32_t>(name[j] - '0');
				++count;
				++j;
			}
			const bool boundaryAfter = j >= name.size() || name[j] == '_' || name[j] == '-' || name[j] == '.';
			if (count >= 2 && count <= 5 && boundaryBefore && boundaryAfter && digits > 0 && digits < 100000)
				return digits;
			i = j > i ? j : i + 1;
			continue;
		}
		++i;
	}
	return 0;
}

bool ReadVersionResource(const std::vector<uint8_t>& file, std::string& fileVersion, std::string& productVersion, std::string& error)
{
	fileVersion.clear();
	productVersion.clear();

	PeInfo info;
	if (!ParsePeFile(file, info, error)) return false;

	uint32_t lfanew = 0;
	if (!ReadU32(file, 0x3C, lfanew))
	{
		error = "invalid e_lfanew";
		return false;
	}
	const size_t optional = lfanew + 24;
	uint16_t magic = 0;
	if (!ReadU16(file, optional, magic))
	{
		error = "truncated optional header";
		return false;
	}
	const size_t dataDirectory = optional + (magic == kMagicPe32Plus ? 112 : 96) + 2 * 8;
	uint32_t resourceRva = 0;
	uint32_t resourceSize = 0;
	if (!ReadU32(file, dataDirectory, resourceRva) || !ReadU32(file, dataDirectory + 4, resourceSize))
	{
		error = "truncated data directory";
		return false;
	}
	if (resourceRva == 0 || resourceSize == 0)
	{
		error = "no resource directory";
		return false;
	}

	size_t directoryOffset = 0;
	if (!RvaToSectionOffset(info, resourceRva, directoryOffset))
	{
		error = "resource directory outside sections";
		return false;
	}

	auto readDirectoryEntries = [&](size_t dirOffset, std::vector<DirectoryEntry>& entries) -> bool
	{
		entries.clear();
		if (dirOffset + 16 > file.size()) return false;
		uint16_t namedEntries = 0;
		uint16_t idEntries = 0;
		if (!ReadU16(file, dirOffset + 16, namedEntries) || !ReadU16(file, dirOffset + 18, idEntries))
			return false;
		for (uint16_t i = 0; i < namedEntries + idEntries; ++i)
		{
			const size_t entry = dirOffset + 16 + static_cast<size_t>(i) * 8;
			if (entry + 8 > file.size()) return false;
			uint32_t id = 0;
			uint32_t offsetToData = 0;
			if (!ReadU32(file, entry, id) || !ReadU32(file, entry + 4, offsetToData)) return false;
			entries.push_back({ id, offsetToData });
		}
		return true;
	};

	std::vector<DirectoryEntry> types;
	if (!readDirectoryEntries(directoryOffset, types))
	{
		error = "bad resource root";
		return false;
	}
	uint32_t typeDirectory = 0;
	bool typeFound = false;
	for (const DirectoryEntry& entry : types)
	{
		if (entry.first == kRtVersion)
		{
			typeDirectory = entry.second & kSubDirectoryMask;
			typeFound = true;
			break;
		}
	}
	if (!typeFound)
	{
		error = "no RT_VERSION resource";
		return false;
	}

	std::vector<DirectoryEntry> names;
	if (!readDirectoryEntries(typeDirectory, names) || names.empty())
	{
		error = "bad version type directory";
		return false;
	}
	std::vector<DirectoryEntry> languages;
	if (!readDirectoryEntries(names.front().second & kSubDirectoryMask, languages) || languages.empty())
	{
		error = "bad version name directory";
		return false;
	}

	const uint32_t dataEntryRva = languages.front().second & kSubDirectoryMask;
	size_t dataEntryOffset = 0;
	if (!RvaToSectionOffset(info, dataEntryRva, dataEntryOffset))
	{
		error = "version data entry outside sections";
		return false;
	}
	uint32_t dataRva = 0;
	uint32_t dataSize = 0;
	if (!ReadU32(file, dataEntryOffset, dataRva) || !ReadU32(file, dataEntryOffset + 4, dataSize))
	{
		error = "truncated version data entry";
		return false;
	}
	if (dataRva == 0 || dataSize < 48)
	{
		error = "version data too small";
		return false;
	}
	size_t dataOffset = 0;
	if (!RvaToSectionOffset(info, dataRva, dataOffset) || dataOffset + dataSize > file.size())
	{
		error = "version data outside file";
		return false;
	}

	const std::vector<uint8_t> data(file.begin() + static_cast<ptrdiff_t>(dataOffset),
		file.begin() + static_cast<ptrdiff_t>(dataOffset + dataSize));

	uint16_t length = 0;
	if (!ReadU16(data, 0, length) || length == 0 || length > data.size())
	{
		error = "bad VS_VERSION_INFO";
		return false;
	}

	WalkVersionChildren(data, length, data.size(), fileVersion, productVersion);
	error.clear();
	return !fileVersion.empty() || !productVersion.empty();
}

std::vector<std::string> FindCandidateGameExes()
{
	std::vector<std::string> candidates;
	std::vector<fs::path> roots;

	if (const char* localAppData = std::getenv("LOCALAPPDATA"))
	{
		roots.push_back(fs::path(localAppData) / "FiveM");
	}
	roots.push_back(fs::path("C:\\FiveM"));
	roots.push_back(fs::path("C:\\Program Files\\FiveM"));

	for (const fs::path& root : roots)
	{
		std::error_code ec;
		if (!fs::exists(root, ec)) continue;
		fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
		const fs::recursive_directory_iterator end;
		for (; it != end && candidates.size() < 8; it.increment(ec))
		{
			if (ec) break;
			if (it.depth() > 4)
			{
				it.disable_recursion_pending();
				continue;
			}
			const fs::path& path = it->path();
			std::error_code fileEc;
			if (!fs::is_regular_file(path, fileEc) || fileEc) continue;
			if (path.extension() != ".exe") continue;
			std::string name = path.filename().string();
			std::transform(name.begin(), name.end(), name.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (name.find("gtaprocess") == std::string::npos) continue;
			candidates.push_back(path.string());
		}
	}
	return candidates;
}

}