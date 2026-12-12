#pragma once

#include <string>
#include <vector>

struct Version
{
	std::vector<int> numbers;
	std::wstring suffix; // 小写，例如 "beta1"、"rc2"、"b"
	bool valid = false;

	std::wstring ToString() const;
};

// 解析 "1.2.3.4" 这类纯版本号
Version ParseVersionString(const std::wstring& text);

// 从目录标题里提取版本号，例如 "VinylArt v2.2" -> 2.2、"Space v0.9b" -> 0.9b
Version ExtractVersionFromTitle(const std::wstring& title);

// a < b 返回负数，相等返回 0
int CompareVersions(const Version& a, const Version& b);

bool VersionIsEmpty(const Version& v);
