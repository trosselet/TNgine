#include "ScriptFieldScanner.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <set>
#include <unordered_map>

namespace TNgine::HeaderTool
{
	namespace
	{
		struct Token
		{
			std::string Text;
			int Line = 0;
		};

		bool IsIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
		bool IsIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
		bool IsIdentifier(const std::string& s) { return !s.empty() && IsIdentStart(s[0]); }

		// Comments, preprocessor lines and literals are dropped (a string becomes "\"\"").
		std::vector<Token> Tokenize(std::string_view src)
		{
			std::vector<Token> tokens;
			int line = 1;
			bool lineStart = true;
			size_t i = 0;
			const size_t n = src.size();
			while (i < n)
			{
				const char c = src[i];
				if (c == '\n') { ++line; lineStart = true; ++i; continue; }
				if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }

				if (c == '#' && lineStart)   // preprocessor line, with continuations
				{
					while (i < n && src[i] != '\n')
					{
						if (src[i] == '\\' && i + 1 < n && (src[i + 1] == '\n' || src[i + 1] == '\r'))
						{
							i += src[i + 1] == '\r' && i + 2 < n && src[i + 2] == '\n' ? 3 : 2;
							++line;
							continue;
						}
						if (src[i] == '/' && i + 1 < n && src[i + 1] == '*')   // block comment on the line
						{
							i += 2;
							while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) { if (src[i] == '\n') ++line; ++i; }
							i += 2;
							continue;
						}
						++i;
					}
					continue;
				}
				lineStart = false;

				if (c == '/' && i + 1 < n && src[i + 1] == '/') { while (i < n && src[i] != '\n') ++i; continue; }
				if (c == '/' && i + 1 < n && src[i + 1] == '*')
				{
					i += 2;
					while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) { if (src[i] == '\n') ++line; ++i; }
					i = std::min(n, i + 2);
					continue;
				}

				// Raw strings: R"delim( ... )delim" (also with u8 / L / u / U prefixes).
				if (c == 'R' && i + 1 < n && src[i + 1] == '"')
				{
					const size_t open = src.find('(', i + 2);
					if (open != std::string_view::npos)
					{
						const std::string close = ")" + std::string(src.substr(i + 2, open - i - 2)) + "\"";
						const size_t end = src.find(close, open + 1);
						const size_t stop = end == std::string_view::npos ? n : end + close.size();
						line += static_cast<int>(std::count(src.begin() + static_cast<std::ptrdiff_t>(i), src.begin() + static_cast<std::ptrdiff_t>(stop), '\n'));
						tokens.push_back({ "\"\"", line });
						i = stop;
						continue;
					}
				}
				if (c == '"' || c == '\'')
				{
					const char quote = c;
					++i;
					while (i < n && src[i] != quote && src[i] != '\n')
					{
						i += src[i] == '\\' ? 2 : 1;
					}
					++i;
					tokens.push_back({ quote == '"' ? "\"\"" : "''", line });
					continue;
				}

				if (IsIdentStart(c))
				{
					const size_t start = i;
					while (i < n && IsIdentChar(src[i])) ++i;
					tokens.push_back({ std::string(src.substr(start, i - start)), line });
					continue;
				}
				if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(src[i + 1]))))
				{
					const size_t start = i;
					while (i < n)
					{
						const char d = src[i];
						if (IsIdentChar(d) || d == '.') { ++i; continue; }
						if (d == '\'' && i + 1 < n && IsIdentChar(src[i + 1])) { ++i; continue; }   // 1'000
						if ((d == '+' || d == '-') && (src[i - 1] == 'e' || src[i - 1] == 'E' || src[i - 1] == 'p' || src[i - 1] == 'P')) { ++i; continue; }
						break;
					}
					tokens.push_back({ std::string(src.substr(start, i - start)), line });
					continue;
				}
				if (c == ':' && i + 1 < n && src[i + 1] == ':') { tokens.push_back({ "::", line }); i += 2; continue; }
				if (c == '&' && i + 1 < n && src[i + 1] == '&') { tokens.push_back({ "&&", line }); i += 2; continue; }
				tokens.push_back({ std::string(1, c), line });
				++i;
			}
			return tokens;
		}

		// Index of the token closing the bracket at `open` ((, [, {), or the end.
		size_t MatchClose(const std::vector<Token>& t, size_t open)
		{
			int depth = 0;
			for (size_t i = open; i < t.size(); ++i)
			{
				const std::string& s = t[i].Text;
				if (s == "(" || s == "[" || s == "{") ++depth;
				else if (s == ")" || s == "]" || s == "}")
				{
					if (--depth == 0) return i;
				}
			}
			return t.size();
		}

		// Tokens joined back into a C++ expression ("- 18.0f" -> "-18.0f").
		std::string Join(const std::vector<Token>& t, size_t begin, size_t end)
		{
			std::string out;
			for (size_t i = begin; i < end; ++i)
			{
				if (!out.empty() && IsIdentChar(out.back()) && IsIdentChar(t[i].Text[0])) out += ' ';
				out += t[i].Text;
			}
			return out;
		}

		struct Options
		{
			bool Field = false;   // TNGINE_FIELD
			bool Hide = false;    // TNGINE_HIDE
			bool Color = false;
			std::string Min, Max, Speed;
			int Line = 0;
		};

		void ParseOptions(const std::vector<Token>& t, size_t begin, size_t end, Options& options, const std::string& file, ScanResult& result)
		{
			size_t i = begin;
			while (i < end)
			{
				if (t[i].Text == ",") { ++i; continue; }
				const std::string name = t[i].Text;
				std::vector<std::string> args;
				size_t next = i + 1;
				if (next < end && t[next].Text == "(")
				{
					const size_t close = MatchClose(t, next);
					size_t argStart = next + 1;
					int depth = 0;
					for (size_t k = next + 1; k <= close && k < end; ++k)
					{
						const std::string& s = t[k].Text;
						if (s == "(" || s == "[" || s == "{") ++depth;
						if (s == ")" || s == "]" || s == "}") --depth;
						if ((s == "," && depth == 0) || k == close)
						{
							args.push_back(Join(t, argStart, k));
							argStart = k + 1;
						}
					}
					next = close + 1;
				}

				if (name == "Range" && args.size() == 2) { options.Min = args[0]; options.Max = args[1]; }
				else if (name == "Speed" && args.size() == 1) options.Speed = args[0];
				else if (name == "Color" || name == "Colour") options.Color = true;
				else result.Warnings.push_back(file + "(" + std::to_string(t[i].Line) + "): warning: unknown field option '" + name +
					"' (Range(min, max), Speed(value), Color)");
				i = next;
			}
		}

		bool EndsWith(std::string_view s, std::string_view suffix)
		{
			return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
		}

		std::string KindOf(const std::string& type)
		{
			if (type == "float") return "Float";
			if (type == "int") return "Int";
			if (type == "bool") return "Bool";
			if (type == "glm::vec3" || type == "::glm::vec3" || type == "vec3") return "Vec3";
			if (type == "Entity" || type == "TNgine::Entity" || type == "::TNgine::Entity") return "Entity";
			if (type == "std::string" || type == "::std::string" || type == "string") return "String";
			return {};
		}

		// One member declaration (`float Speed = 4.0f`, `int A = 1, B = 2`, ...) at class level.
		void AddDeclaration(const std::vector<Token>& stmt, bool isPublic, const Options& options, const std::string& file, ScannedClass& cls, ScanResult& result)
		{
			if (stmt.empty()) return;
			static const std::set<std::string> skipFirst = { "using", "typedef", "friend", "static_assert", "template", "enum", "class",
				"struct", "union", "namespace", "public", "private", "protected", "TNGINE_SCRIPT" };
			if (skipFirst.count(stmt[0].Text)) return;
			static const std::set<std::string> qualifiers = { "static", "constexpr", "const", "&", "*", "&&", "extern", "thread_local",
				"volatile", "operator", "<", "virtual", "consteval", "constinit" };

			// Split the declarators at top-level commas (brackets were folded into single tokens).
			std::vector<std::vector<Token>> parts(1);
			for (const Token& tok : stmt)
			{
				if (tok.Text == ",") parts.emplace_back();
				else parts.back().push_back(tok);
			}

			std::string type;
			for (size_t p = 0; p < parts.size(); ++p)
			{
				const std::vector<Token>& part = parts[p];
				size_t cut = part.size();
				for (size_t k = 0; k < part.size(); ++k)
				{
					if (part[k].Text == "=" || part[k].Text == "{}") { cut = k; break; }
				}
				if (cut == 0) return;
				for (size_t k = 0; k < cut; ++k)
				{
					if (part[k].Text == "()" || part[k].Text == "[]") return;   // function or array
					if (qualifiers.count(part[k].Text)) return;
				}
				const std::string& name = part[cut - 1].Text;
				if (!IsIdentifier(name)) return;
				if (p == 0)
				{
					std::vector<Token> typeTokens;
					for (size_t k = 0; k < cut - 1; ++k)
					{
						if (part[k].Text != "mutable" && part[k].Text != "inline") typeTokens.push_back(part[k]);
					}
					type = Join(typeTokens, 0, typeTokens.size());
				}
				else if (cut != 1) return;   // `, *p` and friends

				if (!isPublic && !options.Field) continue;
				if (options.Hide) continue;

				std::string kind = KindOf(type);
				if (kind.empty())
				{
					if (options.Field)
					{
						result.Warnings.push_back(file + "(" + std::to_string(part[cut - 1].Line) + "): warning: TNGINE_FIELD on '" + name +
							"': type '" + type + "' is not supported (float, int, bool, glm::vec3, Entity, std::string)");
					}
					continue;
				}

				ScannedField field;
				field.Member = name;
				field.Key = FieldKey(name);
				field.Line = part[cut - 1].Line;
				field.Min = options.Min;
				field.Max = options.Max;
				field.Speed = options.Speed;
				if (kind == "Vec3" && (options.Color || EndsWith(field.Key, "Color") || EndsWith(field.Key, "Colour"))) kind = "Color";
				field.Kind = kind;

				const bool duplicate = std::any_of(cls.Fields.begin(), cls.Fields.end(), [&](const ScannedField& f) { return f.Key == field.Key; });
				if (duplicate)
				{
					result.Warnings.push_back(file + "(" + std::to_string(field.Line) + "): warning: field '" + field.Key + "' of " + cls.Name + " is declared twice");
					continue;
				}
				cls.Fields.push_back(std::move(field));
			}
		}

		// The members of a class body: `open` is its '{'. Returns the index of the closing '}'.
		size_t ParseBody(const std::vector<Token>& t, size_t open, bool isStruct, const std::string& file, ScannedClass& cls, ScanResult& result)
		{
			bool isPublic = isStruct;
			std::vector<Token> stmt;
			Options options;
			bool hasParens = false;   // '(' in the statement before any '=': a function

			auto reset = [&]() { stmt.clear(); options = {}; hasParens = false; };

			size_t i = open + 1;
			while (i < t.size())
			{
				const std::string& s = t[i].Text;
				if (s == "}") return i;

				if (stmt.empty() && (s == "public" || s == "private" || s == "protected") && i + 1 < t.size() && t[i + 1].Text == ":")
				{
					isPublic = s == "public";
					reset();
					i += 2;
					continue;
				}
				if (s == "TNGINE_FIELD" || s == "TNGINE_HIDE")
				{
					(s == "TNGINE_FIELD" ? options.Field : options.Hide) = true;
					options.Line = t[i].Line;
					if (i + 1 < t.size() && t[i + 1].Text == "(")
					{
						const size_t close = MatchClose(t, i + 1);
						ParseOptions(t, i + 2, close, options, file, result);
						i = close + 1;
					}
					else
					{
						++i;
					}
					continue;
				}
				if (s == ";")
				{
					AddDeclaration(stmt, isPublic, options, file, cls, result);
					reset();
					++i;
					continue;
				}
				if (s == "{")
				{
					const size_t close = MatchClose(t, i);
					const bool nestedType = !stmt.empty() && (stmt[0].Text == "class" || stmt[0].Text == "struct" || stmt[0].Text == "union" || stmt[0].Text == "enum");
					const bool hasAssign = std::any_of(stmt.begin(), stmt.end(), [](const Token& tok) { return tok.Text == "="; });
					if (nestedType)
					{
						stmt.push_back({ "{}", t[i].Line });   // `struct X { ... } x;`: skipped with its statement
					}
					else if (hasParens && !hasAssign)
					{
						reset();   // function body
						i = close + 1;
						continue;
					}
					else
					{
						stmt.push_back({ "{}", t[i].Line });   // brace initializer
					}
					i = close + 1;
					continue;
				}
				if (s == "(" || s == "[")
				{
					const bool hasAssign = std::any_of(stmt.begin(), stmt.end(), [](const Token& tok) { return tok.Text == "="; });
					if (s == "(" && !hasAssign) hasParens = true;
					stmt.push_back({ s == "(" ? "()" : "[]", t[i].Line });
					i = MatchClose(t, i) + 1;
					continue;
				}
				stmt.push_back(t[i]);
				++i;
			}
			return t.size();
		}

		std::string Escape(const std::string& s)
		{
			std::string out;
			for (char c : s)
			{
				if (c == '"' || c == '\\') out += '\\';
				out += c;
			}
			return out;
		}

		std::string Float(const std::string& expr) { return "static_cast<float>(" + expr + ")"; }
		std::string Int(const std::string& expr) { return "static_cast<int>(" + expr + ")"; }
	}

	std::string FieldKey(std::string_view member)
	{
		std::string_view key = member;
		if (key.size() > 2 && key[0] == 'm' && key[1] == '_') key.remove_prefix(2);
		while (key.size() > 1 && key[0] == '_') key.remove_prefix(1);
		return std::string(key);
	}

	void ScanSource(std::string_view source, const std::string& file, ScanResult& result)
	{
		const std::vector<Token> t = Tokenize(source);
		for (size_t i = 0; i < t.size(); ++i)
		{
			const std::string& s = t[i].Text;
			if (s == "TNGINE_SCRIPT" && i + 3 < t.size() && t[i + 1].Text == "(" && IsIdentifier(t[i + 2].Text) && t[i + 3].Text == ")")
			{
				result.Registered.push_back(t[i + 2].Text);
				continue;
			}
			if (s != "class" && s != "struct") continue;
			if (i > 0 && t[i - 1].Text == "enum") continue;
			if (i + 1 >= t.size() || !IsIdentifier(t[i + 1].Text)) continue;

			ScannedClass cls;
			cls.Name = t[i + 1].Text;
			cls.File = file;
			size_t j = i + 2;
			if (j < t.size() && t[j].Text == "final") ++j;
			if (j >= t.size() || t[j].Text != ":") continue;   // no base class: not a script

			// The first base: `public TNgine::Script` -> Script.
			size_t k = j + 1;
			for (; k < t.size() && t[k].Text != "{" && t[k].Text != ";" && t[k].Text != ","; ++k)
			{
				if (t[k].Text == "<") break;   // templates: not followed
				if (IsIdentifier(t[k].Text) && t[k].Text != "public" && t[k].Text != "protected" && t[k].Text != "private" && t[k].Text != "virtual")
				{
					cls.Base = t[k].Text;
				}
			}
			while (k < t.size() && t[k].Text != "{" && t[k].Text != ";") ++k;
			if (k >= t.size() || t[k].Text != "{" || cls.Base.empty()) continue;

			const size_t close = ParseBody(t, k, s == "struct", file, cls, result);
			result.Classes.push_back(std::move(cls));
			i = close;
		}
	}

	std::string GenerateHeader(const ScanResult& result)
	{
		// Script classes: deriving from Script, directly or through other scanned classes.
		std::unordered_map<std::string, const ScannedClass*> byName;
		for (const ScannedClass& cls : result.Classes) byName.emplace(cls.Name, &cls);
		std::function<bool(const std::string&, int)> isScript = [&](const std::string& name, int depth) -> bool
		{
			if (name == "Script") return true;
			auto it = byName.find(name);
			return depth < 32 && it != byName.end() && isScript(it->second->Base, depth + 1);
		};

		std::string out;
		out += "// Generated by TNgineHeaderTool from the script module's sources: do not edit.\n";
		out += "// The fields each script shows in the editor (public variables and TNGINE_FIELD ones).\n";
		out += "#pragma once\n";

		std::set<std::string> written;
		std::vector<const ScannedClass*> classes;
		for (const ScannedClass& cls : result.Classes)
		{
			if (isScript(cls.Name, 0) && byName[cls.Name] == &cls) classes.push_back(&cls);
		}
		// Bases first, so a derived class can expand its base's macro (any order works for macros,
		// this only keeps the file readable).
		for (const ScannedClass* cls : classes)
		{
			out += "\n// " + cls->Name + " (" + cls->File + ")\n";
			out += "#define TNGINE_GENERATED_FIELDS_" + cls->Name + "(self, fields)";
			std::vector<std::string> lines;
			if (cls->Base != "Script" && byName.count(cls->Base)) lines.push_back("TNGINE_GENERATED_FIELDS_" + cls->Base + "(self, fields)");
			for (const ScannedField& f : cls->Fields)
			{
				const std::string method = f.Kind == "Entity" ? "EntityRef" : f.Kind;
				const std::string head = "fields." + method + "(\"" + Escape(f.Key) + "\", self." + f.Member;
				std::string line;
				if (f.Kind == "Float")
				{
					if (!f.Min.empty() || !f.Speed.empty())
					{
						line = head + ", " + Float(f.Min.empty() ? "0" : f.Min) + ", " + Float(f.Max.empty() ? "0" : f.Max);
						if (!f.Speed.empty()) line += ", " + Float(f.Speed);
						line += ");";
					}
					else line = head + ");";
				}
				else if (f.Kind == "Int")
				{
					line = f.Min.empty() ? head + ");" : head + ", " + Int(f.Min) + ", " + Int(f.Max) + ");";
				}
				else if (f.Kind == "Vec3")
				{
					line = f.Speed.empty() ? head + ");" : head + ", " + Float(f.Speed) + ");";
				}
				else
				{
					line = head + ");";   // Bool, Color
				}
				lines.push_back(line);
			}
			for (const std::string& line : lines) out += " \\\n\t" + line;
			out += "\n";
			written.insert(cls->Name);
		}

		// Registered names whose class was not found (a template, a macro...): no fields.
		std::set<std::string> registered(result.Registered.begin(), result.Registered.end());
		for (const std::string& name : registered)
		{
			if (written.count(name)) continue;
			out += "\n// " + name + ": class not found in the sources, no fields\n";
			out += "#define TNGINE_GENERATED_FIELDS_" + name + "(self, fields)\n";
		}
		return out;
	}
}
