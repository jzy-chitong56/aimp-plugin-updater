#pragma once

#include <string>

class Config
{
public:
	void SetPath(const std::wstring& path) { iniPath = path; }
	const std::wstring& Path() const { return iniPath; }

	bool GetBool(const wchar_t* section, const wchar_t* key, bool defaultValue) const;
	void SetBool(const wchar_t* section, const wchar_t* key, bool value);

	int GetInt(const wchar_t* section, const wchar_t* key, int defaultValue) const;
	void SetInt(const wchar_t* section, const wchar_t* key, int value);

	std::wstring GetString(const wchar_t* section, const wchar_t* key, const std::wstring& defaultValue) const;
	void SetString(const wchar_t* section, const wchar_t* key, const std::wstring& value);
	void DeleteValue(const wchar_t* section, const wchar_t* key);

private:
	std::wstring iniPath;
};
