#pragma once

#include <string>
#include <vector>

#include "Version.h"

struct CatalogEntry
{
	int id = 0;
	std::wstring title;
	std::wstring author;
	std::wstring date;       // 2026-12-11
	std::wstring appVersion; // v5.40 or newer
	std::wstring type;       // Extensions / Visualizations / ...
	std::wstring target;     // Windows 32-bit, Windows 64-bit
	std::wstring downloadPath; // /?do=catalog.download&id=1408
	std::wstring topicPath;    // /forum/index.php?topic=78496
	int downloads = 0;

	Version version; // 从标题里解析，可能无效

	bool SupportsX86() const;
	bool SupportsX64() const;
};

std::vector<CatalogEntry> ParseCatalogPage(const std::string& htmlUtf8);
