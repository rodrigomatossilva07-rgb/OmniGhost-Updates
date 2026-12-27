#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace emf
{

struct Signature
{
	std::string name;
	std::string group;
	bool rip{ false };
	std::string pattern;
};

struct BuildDb
{
	uint32_t build{ 0 };
	std::string label;
	std::vector<Signature> signatures;
};

struct KnownOffsetEntry
{
	std::string field;
	uint64_t rva{ 0 };
};

struct KnownBuildTable
{
	uint32_t build{ 0 };
	std::vector<KnownOffsetEntry> fields;
};

struct PeSection
{
	std::string name;
	uint32_t virtualAddress{ 0 };
	uint32_t virtualSize{ 0 };
	uint32_t rawDataOffset{ 0 };
	uint32_t rawDataSize{ 0 };
	uint32_t characteristics{ 0 };
};

struct PeInfo
{
	uint16_t machine{ 0 };
	uint64_t imageBase{ 0 };
	uint32_t sectionAlignment{ 0 };
	uint32_t fileAlignment{ 0 };
	std::vector<PeSection> sections;
};

struct ScanHit
{
	std::string name;
	std::string group;
	bool rip{ false };
	bool found{ false };
	uint64_t rva{ 0 };
	uint64_t fileOffset{ 0 };
	int totalHits{ 0 };
	std::string error;
};

struct Detection
{
	std::string exePath;
	bool exeFound{ false };
	uint32_t buildFromName{ 0 };
	std::string fileVersion;
	std::string productVersion;
	uint32_t buildFromVersion{ 0 };
	uint32_t resolvedBuild{ 0 };
	std::string resolveSource{ "unknown" };
	std::vector<uint32_t> knownTableBuilds;
	std::vector<uint32_t> signatureDbBuilds;
};

struct ScanReport
{
	Detection detection;
	uint32_t signatureDbBuild{ 0 };
	std::vector<ScanHit> patternHits;
	std::vector<KnownBuildTable> knownTables;
	std::string generatedUtc;
};

bool LoadSignatureDb(std::vector<BuildDb>& out, std::string& error);
bool LoadKnownOffsets(std::vector<KnownBuildTable>& out, std::string& currentBuildOut, std::string& error);
const BuildDb* FindBuildDb(const std::vector<BuildDb>& dbs, uint32_t build);
const KnownBuildTable* FindKnownTable(const std::vector<KnownBuildTable>& tables, uint32_t build);

bool ParsePeFile(const std::vector<uint8_t>& file, PeInfo& info, std::string& error);
std::vector<int> ParsePattern(const std::string& pattern);
bool FileOffsetToRva(const PeInfo& info, uint64_t fileOffset, uint64_t& rva, std::string& error);
uint32_t DetectBuildFromFileName(const std::string& path);
bool ReadVersionResource(const std::vector<uint8_t>& file, std::string& fileVersion, std::string& productVersion, std::string& error);
std::vector<std::string> FindCandidateGameExes();

ScanHit ScanFileForSignature(const std::vector<uint8_t>& file, const PeInfo& info, const Signature& signature);

}