#include "emf_common.h"
#include "emf_json.h"

#include <Windows.h>
#include <algorithm>
#include <cstdlib>

namespace emf
{
namespace
{

constexpr WORD kIdSignatures = 101;
constexpr WORD kIdKnownOffsets = 102;
constexpr WORD kRcData = 10;

std::vector<uint8_t> LoadRcData(WORD id)
{
	const HMODULE module = ::GetModuleHandleW(nullptr);
	if (!module) return {};
	const HRSRC handle = ::FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(kRcData));
	if (!handle) return {};
	const HGLOBAL global = ::LoadResource(module, handle);
	if (!global) return {};
	const void* pointer = ::LockResource(global);
	const DWORD size = ::SizeofResource(module, handle);
	if (!pointer || size == 0) return {};
	const uint8_t* bytes = static_cast<const uint8_t*>(pointer);
	return { bytes, bytes + size };
}

std::string Utf8(const std::vector<uint8_t>& bytes)
{
	return std::string(bytes.begin(), bytes.end());
}

bool AsUint32(const emfjson::Value& value, uint32_t& out)
{
	if (value.type == emfjson::Type::Number)
	{
		if (value.number < 0.0 || value.number > 4294967295.0) return false;
		out = static_cast<uint32_t>(value.number);
		return out > 0;
	}
	if (value.type == emfjson::Type::String)
	{
		char* end = nullptr;
		const unsigned long parsed = std::strtoul(value.stringValue.c_str(), &end, 10);
		if (!end || *end != '\0' || parsed == 0 || parsed > 0xFFFFFFFF) return false;
		out = static_cast<uint32_t>(parsed);
		return true;
	}
	return false;
}

uint64_t ParseHex(const std::string& text)
{
	if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
		return std::strtoull(text.c_str() + 2, nullptr, 16);
	return std::strtoull(text.c_str(), nullptr, 16);
}

}

bool LoadSignatureDb(std::vector<BuildDb>& out, std::string& error)
{
	out.clear();
	const std::vector<uint8_t> bytes = LoadRcData(kIdSignatures);
	if (bytes.empty())
	{
		error = "signatures resource missing from executable";
		return false;
	}

	emfjson::Value root;
	std::string jsonError;
	if (!emfjson::Parse(Utf8(bytes), root, jsonError))
	{
		error = "signatures JSON invalid: " + jsonError;
		return false;
	}

	const emfjson::Value* builds = root.Find("builds");
	if (!builds || builds->type != emfjson::Type::Array)
	{
		error = "signatures JSON has no builds array";
		return false;
	}

	for (const emfjson::Value& buildValue : builds->array)
	{
		BuildDb db;
		const emfjson::Value* buildField = buildValue.Find("build");
		if (!buildField || !AsUint32(*buildField, db.build))
		{
			error = "build entry without valid build number";
			return false;
		}

		const emfjson::Value* label = buildValue.Find("label");
		if (label && label->type == emfjson::Type::String)
			db.label = label->stringValue;

		const emfjson::Value* signatures = buildValue.Find("signatures");
		if (!signatures || signatures->type != emfjson::Type::Array)
		{
			error = "build entry without signatures";
			return false;
		}
		for (const emfjson::Value& signatureValue : signatures->array)
		{
			const emfjson::Value* name = signatureValue.Find("name");
			const emfjson::Value* pattern = signatureValue.Find("pattern");
			if (!name || !pattern
				|| name->type != emfjson::Type::String
				|| pattern->type != emfjson::Type::String)
				continue;

			Signature signature;
			signature.name = name->stringValue;
			signature.pattern = pattern->stringValue;
			const emfjson::Value* group = signatureValue.Find("group");
			if (group && group->type == emfjson::Type::String)
				signature.group = group->stringValue;
			const emfjson::Value* rip = signatureValue.Find("rip");
			if (rip && rip->type == emfjson::Type::Bool)
				signature.rip = rip->boolValue;
			if (!signature.name.empty() && !signature.pattern.empty())
				db.signatures.push_back(std::move(signature));
		}
		if (!db.signatures.empty())
			out.push_back(std::move(db));
	}

	if (out.empty())
	{
		error = "signatures database contains no usable builds";
		return false;
	}
	std::sort(out.begin(), out.end(), [](const BuildDb& a, const BuildDb& b) { return a.build < b.build; });
	error.clear();
	return true;
}

bool LoadKnownOffsets(std::vector<KnownBuildTable>& out, std::string& currentBuildOut, std::string& error)
{
	out.clear();
	currentBuildOut.clear();
	const std::vector<uint8_t> bytes = LoadRcData(kIdKnownOffsets);
	if (bytes.empty())
	{
		error = "known offsets resource missing from executable";
		return false;
	}

	emfjson::Value root;
	std::string jsonError;
	if (!emfjson::Parse(Utf8(bytes), root, jsonError))
	{
		error = "known offsets JSON invalid: " + jsonError;
		return false;
	}

	const emfjson::Value* build = root.Find("build");
	if (build && build->type == emfjson::Type::String)
		currentBuildOut = build->stringValue;

	const emfjson::Value* builds = root.Find("builds");
	if (!builds || builds->type != emfjson::Type::Object)
	{
		error = "known offsets has no builds object";
		return false;
	}

	for (const auto& entry : builds->object)
	{
		KnownBuildTable table;
		char* end = nullptr;
		const unsigned long buildNumber = std::strtoul(entry.first.c_str(), &end, 10);
		if (!end || *end != '\0' || buildNumber == 0) continue;
		table.build = static_cast<uint32_t>(buildNumber);
		if (entry.second.type != emfjson::Type::Object) continue;
		for (const auto& field : entry.second.object)
		{
			if (field.second.type != emfjson::Type::String) continue;
			KnownOffsetEntry offset;
			offset.field = field.first;
			offset.rva = ParseHex(field.second.stringValue);
			table.fields.push_back(std::move(offset));
		}
		if (!table.fields.empty())
			out.push_back(std::move(table));
	}

	if (out.empty())
	{
		error = "known offsets database contains no usable builds";
		return false;
	}
	std::sort(out.begin(), out.end(), [](const KnownBuildTable& a, const KnownBuildTable& b) { return a.build < b.build; });
	error.clear();
	return true;
}

const BuildDb* FindBuildDb(const std::vector<BuildDb>& dbs, uint32_t build)
{
	for (const BuildDb& db : dbs)
	{
		if (db.build == build) return &db;
	}
	return nullptr;
}

const KnownBuildTable* FindKnownTable(const std::vector<KnownBuildTable>& tables, uint32_t build)
{
	for (const KnownBuildTable& table : tables)
	{
		if (table.build == build) return &table;
	}
	return nullptr;
}

}