#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace emfjson
{

enum class Type
{
	Null,
	Bool,
	Number,
	String,
	Array,
	Object
};

struct Value
{
	Type type{ Type::Null };
	bool boolValue{ false };
	double number{ 0.0 };
	std::string stringValue;
	std::vector<Value> array;
	std::map<std::string, Value> object;

	const Value* Find(const std::string& key) const
	{
		if (type != Type::Object) return nullptr;
		const auto it = object.find(key);
		return it == object.end() ? nullptr : &it->second;
	}
};

class Parser
{
public:
	explicit Parser(const std::string& text) : text_(text) {}

	bool Parse(Value& out, std::string& error)
	{
		if (text_.size() > kMaximumBytes)
		{
			error = "payload too large";
			return false;
		}
		SkipWhitespace();
		if (!ParseValue(out, 0, error)) return false;
		SkipWhitespace();
		if (pos_ != text_.size())
		{
			error = "trailing content at offset " + std::to_string(pos_);
			return false;
		}
		return true;
	}

private:
	static constexpr size_t kMaximumBytes = 1024u * 1024u;
	static constexpr int kMaximumDepth = 32;
	static constexpr int kMaximumNodes = 100000;

	const std::string& text_;
	size_t pos_{ 0 };
	int nodes_{ 0 };

	void SkipWhitespace()
	{
		while (pos_ < text_.size())
		{
			const char c = text_[pos_];
			if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
			else break;
		}
	}

	bool ParseValue(Value& out, int depth, std::string& error)
	{
		if (depth > kMaximumDepth)
		{
			error = "maximum nesting depth exceeded";
			return false;
		}
		if (++nodes_ > kMaximumNodes)
		{
			error = "maximum node count exceeded";
			return false;
		}
		if (pos_ >= text_.size())
		{
			error = "unexpected end of input";
			return false;
		}
		switch (text_[pos_])
		{
		case '{': return ParseObject(out, depth, error);
		case '[': return ParseArray(out, depth, error);
		case '"':
		{
			std::string text;
			if (!ParseString(text, error)) return false;
			out.type = Type::String;
			out.stringValue = std::move(text);
			return true;
		}
		case 't':
			if (text_.compare(pos_, 4, "true") == 0) { pos_ += 4; out.type = Type::Bool; out.boolValue = true; return true; }
			error = "invalid literal";
			return false;
		case 'f':
			if (text_.compare(pos_, 5, "false") == 0) { pos_ += 5; out.type = Type::Bool; out.boolValue = false; return true; }
			error = "invalid literal";
			return false;
		case 'n':
			if (text_.compare(pos_, 4, "null") == 0) { pos_ += 4; out.type = Type::Null; return true; }
			error = "invalid literal";
			return false;
		default:
			return ParseNumber(out, error);
		}
	}

	bool ParseObject(Value& out, int depth, std::string& error)
	{
		++pos_;
		out.type = Type::Object;
		out.object.clear();
		SkipWhitespace();
		if (pos_ < text_.size() && text_[pos_] == '}')
		{
			++pos_;
			return true;
		}
		while (true)
		{
			SkipWhitespace();
			if (pos_ >= text_.size() || text_[pos_] != '"')
			{
				error = "expected object key";
				return false;
			}
			std::string key;
			if (!ParseString(key, error)) return false;
			SkipWhitespace();
			if (pos_ >= text_.size() || text_[pos_] != ':')
			{
				error = "expected ':'";
				return false;
			}
			++pos_;
			SkipWhitespace();
			Value member;
			if (!ParseValue(member, depth + 1, error)) return false;
			out.object[std::move(key)] = std::move(member);
			SkipWhitespace();
			if (pos_ < text_.size() && text_[pos_] == ',')
			{
				++pos_;
				continue;
			}
			if (pos_ < text_.size() && text_[pos_] == '}')
			{
				++pos_;
				return true;
			}
			error = "expected ',' or '}'";
			return false;
		}
	}

	bool ParseArray(Value& out, int depth, std::string& error)
	{
		++pos_;
		out.type = Type::Array;
		out.array.clear();
		SkipWhitespace();
		if (pos_ < text_.size() && text_[pos_] == ']')
		{
			++pos_;
			return true;
		}
		while (true)
		{
			SkipWhitespace();
			Value element;
			if (!ParseValue(element, depth + 1, error)) return false;
			out.array.push_back(std::move(element));
			SkipWhitespace();
			if (pos_ < text_.size() && text_[pos_] == ',')
			{
				++pos_;
				continue;
			}
			if (pos_ < text_.size() && text_[pos_] == ']')
			{
				++pos_;
				return true;
			}
			error = "expected ',' or ']'";
			return false;
		}
	}

	static void AppendUtf8(std::string& out, uint32_t codePoint)
	{
		if (codePoint <= 0x7F)
		{
			out.push_back(static_cast<char>(codePoint));
		}
		else if (codePoint <= 0x7FF)
		{
			out.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
			out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
		}
		else if (codePoint <= 0xFFFF)
		{
			out.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
			out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
		}
		else
		{
			out.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
			out.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
		}
	}

	bool ParseHex4(uint16_t& out)
	{
		if (pos_ + 4 > text_.size()) return false;
		uint32_t value = 0;
		for (int i = 0; i < 4; ++i)
		{
			const char c = text_[pos_ + i];
			value <<= 4;
			if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
			else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
			else return false;
		}
		out = static_cast<uint16_t>(value);
		pos_ += 4;
		return true;
	}

	bool ParseString(std::string& out, std::string& error)
	{
		++pos_;
		out.clear();
		while (pos_ < text_.size())
		{
			const char c = text_[pos_];
			if (c == '"')
			{
				++pos_;
				return true;
			}
			if (c == '\\')
			{
				++pos_;
				if (pos_ >= text_.size()) break;
				const char escape = text_[pos_++];
				switch (escape)
				{
				case '"': out.push_back('"'); break;
				case '\\': out.push_back('\\'); break;
				case '/': out.push_back('/'); break;
				case 'b': out.push_back('\b'); break;
				case 'f': out.push_back('\f'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				case 't': out.push_back('\t'); break;
				case 'u':
				{
					uint16_t unit = 0;
					if (!ParseHex4(unit))
					{
						error = "invalid \\u escape";
						return false;
					}
					uint32_t codePoint = unit;
					if (unit >= 0xD800 && unit <= 0xDBFF && pos_ + 6 <= text_.size()
						&& text_[pos_] == '\\' && text_[pos_ + 1] == 'u')
					{
						const size_t saved = pos_;
						pos_ += 2;
						uint16_t low = 0;
						if (ParseHex4(low) && low >= 0xDC00 && low <= 0xDFFF)
							codePoint = 0x10000 + ((static_cast<uint32_t>(unit) - 0xD800) << 10) + (low - 0xDC00);
						else
							pos_ = saved;
					}
					AppendUtf8(out, codePoint);
					break;
				}
				default:
					error = "invalid escape character";
					return false;
				}
				continue;
			}
			if (static_cast<unsigned char>(c) < 0x20)
			{
				error = "control character in string";
				return false;
			}
			out.push_back(c);
			++pos_;
		}
		error = "unterminated string";
		return false;
	}

	bool ParseNumber(Value& out, std::string& error)
	{
		const size_t start = pos_;
		if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
		bool digits = false;
		while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9')
		{
			++pos_;
			digits = true;
		}
		if (pos_ < text_.size() && text_[pos_] == '.')
		{
			++pos_;
			while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9')
			{
				++pos_;
				digits = true;
			}
		}
		if (!digits)
		{
			error = "invalid number at offset " + std::to_string(start);
			return false;
		}
		if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E'))
		{
			++pos_;
			if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
			while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
		}
		out.type = Type::Number;
		out.number = strtod(text_.substr(start, pos_ - start).c_str(), nullptr);
		return true;
	}
};

inline bool Parse(const std::string& text, Value& out, std::string& error)
{
	Parser parser(text);
	return parser.Parse(out, error);
}

}