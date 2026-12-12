#include "Catalog.h"

#include "Util.h"

#include <algorithm>
#include <cwctype>

namespace
{
	bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

	std::wstring DecodeEntities(const std::wstring& text)
	{
		std::wstring result;
		result.reserve(text.size());

		for (size_t i = 0; i < text.size(); ++i) {
			if (text[i] != L'&') {
				result += text[i];
				continue;
			}

			size_t semicolon = text.find(L';', i);
			if (semicolon == std::wstring::npos || semicolon - i > 8) {
				result += text[i];
				continue;
			}

			std::wstring entity = text.substr(i + 1, semicolon - i - 1);
			if (entity == L"amp") {
				result += L'&';
			} else if (entity == L"lt") {
				result += L'<';
			} else if (entity == L"gt") {
				result += L'>';
			} else if (entity == L"quot") {
				result += L'"';
			} else if (entity == L"#39" || entity == L"apos") {
				result += L'\'';
			} else if (entity == L"nbsp") {
				result += L' ';
			} else if (!entity.empty() && entity[0] == L'#' && entity.size() > 1) {
				long value = 0;
				bool hex = entity[1] == L'x' || entity[1] == L'X';
				size_t start = hex ? 2 : 1;
				for (size_t k = start; k < entity.size(); ++k) {
					wchar_t c = entity[k];
					int digit = 0;
					if (c >= L'0' && c <= L'9')
						digit = c - L'0';
					else if (hex && c >= L'a' && c <= L'f')
						digit = 10 + c - L'a';
					else if (hex && c >= L'A' && c <= L'F')
						digit = 10 + c - L'A';
					else {
						value = -1;
						break;
					}
					value = value * (hex ? 16 : 10) + digit;
				}
				if (value > 0) {
					result += (wchar_t)value;
					i = semicolon;
					continue;
				}
				result += text[i];
			} else {
				result += text[i];
				continue;
			}
			i = semicolon;
		}

		return result;
	}

	// 在 text 中查找 key 之后、delimiter 之前的文本
	std::wstring ValueAfter(const std::wstring& text, const std::wstring& key, const std::wstring& delimiter)
	{
		size_t start = text.find(key);
		if (start == std::wstring::npos)
			return std::wstring();
		start += key.size();
		size_t stop = text.find(delimiter, start);
		if (stop == std::wstring::npos)
			stop = text.size();
		return Trim(DecodeEntities(text.substr(start, stop - start)));
	}

	int DigitsAfter(const std::wstring& text, size_t start)
	{
		long value = 0;
		bool found = false;
		for (size_t i = start; i < text.size() && IsDigit(text[i]); ++i) {
			found = true;
			value = value * 10 + (text[i] - L'0');
			if (value > 100000000)
				value = 100000000;
		}
		return found ? (int)value : 0;
	}

	std::wstring FindDate(const std::wstring& text)
	{
		for (size_t i = 0; i + 10 <= text.size(); ++i) {
			if (!IsDigit(text[i]))
				continue;
			const wchar_t* pattern = L"dddd-dd-dd";
			bool matched = true;
			for (size_t k = 0; k < 10 && matched; ++k) {
				if (pattern[k] == L'd')
					matched = IsDigit(text[i + k]);
				else
					matched = text[i + k] == L'-';
			}
			if (matched)
				return text.substr(i, 10);
		}
		return std::wstring();
	}
}

bool CatalogEntry::SupportsX86() const
{
	if (target.empty())
		return true;
	return target.find(L"32-bit") != std::wstring::npos;
}

bool CatalogEntry::SupportsX64() const
{
	if (target.empty())
		return true;
	return target.find(L"64-bit") != std::wstring::npos;
}

std::vector<CatalogEntry> ParseCatalogPage(const std::string& htmlUtf8)
{
	std::vector<CatalogEntry> entries;
	const std::wstring html = Utf8ToWide(htmlUtf8);
	const std::wstring cardMarker = L"<div class=\"card no_font_boosting\">";

	size_t position = 0;
	while ((position = html.find(cardMarker, position)) != std::wstring::npos) {
		size_t next = html.find(cardMarker, position + cardMarker.size());
		std::wstring block = html.substr(position, next == std::wstring::npos ? std::wstring::npos : next - position);
		position = next == std::wstring::npos ? html.size() : next;

		CatalogEntry entry;

		size_t recIdPos = block.find(L"rec_id=");
		if (recIdPos == std::wstring::npos)
			continue;
		entry.id = DigitsAfter(block, recIdPos + 7);
		if (entry.id == 0)
			continue;

		size_t h1Start = block.find(L"<h1>");
		if (h1Start != std::wstring::npos) {
			size_t h1End = block.find(L"</h1>", h1Start);
			if (h1End != std::wstring::npos) {
				std::wstring inner = block.substr(h1Start, h1End - h1Start);
				size_t aTag = inner.find(L"<a ");
				size_t textStart = aTag == std::wstring::npos ? std::wstring::npos : inner.find(L'>', aTag);
				size_t textEnd = textStart == std::wstring::npos ? std::wstring::npos : inner.find(L"</a>", textStart);
				if (textStart != std::wstring::npos && textEnd != std::wstring::npos && textEnd > textStart)
					entry.title = Trim(DecodeEntities(inner.substr(textStart + 1, textEnd - textStart - 1)));
			}
		}

		size_t h2Start = block.find(L"<h2>");
		if (h2Start != std::wstring::npos) {
			size_t h2End = block.find(L"</h2>", h2Start);
			if (h2End != std::wstring::npos) {
				std::wstring inner = block.substr(h2Start, h2End - h2Start);
				size_t aTag = inner.find(L"<a ");
				size_t textStart = aTag == std::wstring::npos ? std::wstring::npos : inner.find(L'>', aTag);
				size_t textEnd = textStart == std::wstring::npos ? std::wstring::npos : inner.find(L"</a>", textStart);
				if (textStart != std::wstring::npos && textEnd != std::wstring::npos && textEnd > textStart)
					entry.author = Trim(DecodeEntities(inner.substr(textStart + 1, textEnd - textStart - 1)));
			}
		}

		entry.date = FindDate(block);
		entry.appVersion = ValueAfter(block, L"<b>App Version</b>:", L"<br");
		entry.type = ValueAfter(block, L"<b>Type</b>:", L"<br");
		entry.target = ValueAfter(block, L"<b>Target</b>:", L"<br");

		size_t downloadsPos = block.find(L"Downloads:");
		if (downloadsPos != std::wstring::npos)
			entry.downloads = DigitsAfter(block, downloadsPos + 10);

		size_t topicPos = block.find(L"topic=");
		if (topicPos != std::wstring::npos) {
			size_t end = block.find(L'"', topicPos);
			entry.topicPath = L"/forum/index.php?topic=" + block.substr(topicPos + 6, end - topicPos - 6);
		}

		size_t downloadPos = block.find(L"catalog.download");
		if (downloadPos != std::wstring::npos) {
			size_t hrefStart = block.rfind(L"href=\"", downloadPos);
			size_t hrefEnd = block.find(L'"', hrefStart + 6);
			if (hrefStart != std::wstring::npos && hrefEnd != std::wstring::npos) {
				entry.downloadPath = DecodeEntities(block.substr(hrefStart + 6, hrefEnd - hrefStart - 6));
			}
		}
		if (entry.downloadPath.empty())
			entry.downloadPath = L"/?do=catalog.download&id=" + std::to_wstring(entry.id);

		entry.version = ExtractVersionFromTitle(entry.title);
		entries.push_back(entry);
	}

	return entries;
}
