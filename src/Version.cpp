#include "Version.h"

#include "Util.h"

#include <algorithm>

namespace
{
	bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }
	bool IsAlpha(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'); }

	// 解析一个完整 token，如 "v1.6.6"、"2.2"、"0.9b"、"1.0-RC1"
	bool ParseToken(const std::wstring& token, Version& result)
	{
		size_t i = 0;
		if (i < token.size() && (token[i] == L'v' || token[i] == L'V')) {
			// 只有明确是 "v1.2" 形式才跳过，避免把 "version" 当版本
			if (i + 1 < token.size() && IsDigit(token[i + 1]))
				++i;
			else
				return false;
		}

		std::vector<int> numbers;
		size_t digitsStart = i;
		while (i < token.size()) {
			if (!IsDigit(token[i]))
				return false;
			long value = 0;
			while (i < token.size() && IsDigit(token[i])) {
				value = value * 10 + (token[i] - L'0');
				if (value > 100000)
					value = 100000;
				++i;
			}
			numbers.push_back((int)value);
			if (i < token.size() && token[i] == L'.') {
				if (i + 1 >= token.size() || !IsDigit(token[i + 1]))
					return false; // 末尾的点忽略
				++i;
				continue;
			}
			break;
		}

		if (numbers.size() < 2 || i == digitsStart)
			return false;

		// 后缀（beta/rc/b1 之类）
		size_t suffixStart = i;
		while (i < token.size() && (IsAlpha(token[i]) || IsDigit(token[i])))
			++i;

		// 允许结尾的 "." 或 "-"
		while (i < token.size() && (token[i] == L'.' || token[i] == L'-'))
			++i;

		if (i != token.size())
			return false;

		result.numbers = numbers;
		result.suffix = ToLower(token.substr(suffixStart));
		result.valid = true;
		return true;
	}

	std::vector<std::wstring> SplitTokens(const std::wstring& text)
	{
		std::vector<std::wstring> tokens;
		std::wstring current;
		for (wchar_t c : text) {
			if (iswspace(c)) {
				if (!current.empty()) {
					tokens.push_back(current);
					current.clear();
				}
			} else {
				current += c;
			}
		}
		if (!current.empty())
			tokens.push_back(current);
		return tokens;
	}

	int SuffixRank(const std::wstring& suffix)
	{
		if (suffix.empty())
			return 4;
		if (suffix.compare(0, 2, L"rc") == 0)
			return 3;
		if (suffix.compare(0, 4, L"beta") == 0 || suffix == L"b")
			return 2;
		if (suffix.compare(0, 5, L"alpha") == 0 || suffix == L"a")
			return 1;
		return 0;
	}

	int SuffixNumber(const std::wstring& suffix)
	{
		int value = 0;
		for (wchar_t c : suffix) {
			if (IsDigit(c))
				value = value * 10 + (c - L'0');
		}
		return value;
	}
}

std::wstring Version::ToString() const
{
	std::wstring result = TrimVersionZeros(numbers);
	if (!suffix.empty())
		result += suffix;
	return result;
}

bool VersionIsEmpty(const Version& v)
{
	return !v.valid || v.numbers.empty();
}

Version ParseVersionString(const std::wstring& text)
{
	Version result;
	std::wstring value = Trim(text);
	if (value.empty())
		return result;

	// 允许 "1.2.3.4" 与 "1,2,3,4"
	std::replace(value.begin(), value.end(), L',', L'.');
	ParseToken(value, result);
	return result;
}

Version ExtractVersionFromTitle(const std::wstring& title)
{
	Version result;
	std::vector<std::wstring> tokens = SplitTokens(title);

	// 从标题尾部往前找，最多看 4 个 token
	int checked = 0;
	for (int i = (int)tokens.size() - 1; i >= 0 && checked < 4; --i, ++checked) {
		std::wstring token = tokens[i];
		while (!token.empty() && (token.back() == L',' || token.back() == L')' || token.back() == L'(' || token.back() == L';'))
			token.pop_back();
		if (token.empty())
			continue;
		if (ParseToken(token, result))
			return result;
	}

	return Version();
}

int CompareVersions(const Version& a, const Version& b)
{
	if (!a.valid && !b.valid)
		return 0;
	if (!a.valid)
		return -1;
	if (!b.valid)
		return 1;

	size_t count = (std::max)(a.numbers.size(), b.numbers.size());
	for (size_t i = 0; i < count; ++i) {
		int left = i < a.numbers.size() ? a.numbers[i] : 0;
		int right = i < b.numbers.size() ? b.numbers[i] : 0;
		if (left != right)
			return left < right ? -1 : 1;
	}

	int rankLeft = SuffixRank(a.suffix);
	int rankRight = SuffixRank(b.suffix);
	if (rankLeft != rankRight)
		return rankLeft < rankRight ? -1 : 1;

	int numberLeft = SuffixNumber(a.suffix);
	int numberRight = SuffixNumber(b.suffix);
	if (numberLeft != numberRight)
		return numberLeft < numberRight ? -1 : 1;

	return 0;
}
