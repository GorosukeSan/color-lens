#pragma once
#include <initializer_list>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Declarative command-line options. A program lists what it accepts; anything else is an error, so a misspelt
// option never runs with a default the caller did not ask for.

enum class OptionType { Flag, Text, Integer };

struct Option {
    std::wstring_view name; // without the leading "--"
    OptionType type = OptionType::Flag;
    std::string_view value; // placeholder shown in the usage text
    int minimum = 0;        // Integer only
    int maximum = 0;
    std::wstring_view excludes = {}; // an option that cannot be given together with this one
};

using OptionList = std::vector<Option>;

OptionList Join(std::initializer_list<OptionList> lists);
std::string Usage(std::span<const Option> options);

class ParsedOptions {
public:
    bool Has(std::wstring_view name) const { return values_.contains(name); }
    std::wstring Text(std::wstring_view name, std::wstring_view fallback = {}) const;
    int Integer(std::wstring_view name, int fallback) const;
    const std::vector<std::wstring>& Positionals() const { return positionals_; }

private:
    friend std::optional<ParsedOptions> ParseOptions(std::span<const std::wstring>, std::span<const Option>, size_t,
                                                     std::string&);
    std::map<std::wstring, std::wstring, std::less<>> values_;
    std::vector<std::wstring> positionals_;
};

std::optional<ParsedOptions> ParseOptions(std::span<const std::wstring> arguments, std::span<const Option> options,
                                          size_t maximumPositionals, std::string& error);

// The options as they were given, each with a space in front, for handing them to another process.
std::wstring WriteOptions(const ParsedOptions& parsed, std::span<const Option> options);

// The arguments of a command line, without the program name.
std::vector<std::wstring> SplitCommandLine(const wchar_t* commandLine);
