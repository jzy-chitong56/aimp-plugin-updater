#pragma once

#include <windows.h>
#include <string>
#include <vector>

std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);

std::wstring JoinPath(const std::wstring& a, const std::wstring& b);
std::wstring DirName(const std::wstring& path);
std::wstring BaseName(const std::wstring& path);
std::wstring StripTrailingSlashes(const std::wstring& path);

std::wstring ToLower(std::wstring s);
std::wstring Trim(const std::wstring& s);
bool StartsWithI(const std::wstring& s, const std::wstring& prefix);

bool FileExists(const std::wstring& path);
bool DirExists(const std::wstring& path);
bool EnsureDir(const std::wstring& path);
bool DeleteTree(const std::wstring& path);
bool CopyTree(const std::wstring& src, const std::wstring& dst, std::wstring* error);

std::vector<std::wstring> ListSubDirs(const std::wstring& dir);
std::vector<std::wstring> FindFiles(const std::wstring& dir, const std::wstring& ext);

bool ReadAllBytes(const std::wstring& path, std::vector<unsigned char>& out);
bool WriteAllBytes(const std::wstring& path, const void* data, size_t size);
bool ReadAllText(const std::wstring& path, std::string& out);
bool WriteAllText(const std::wstring& path, const std::string& text);

// "1.2.3.0" -> "1.2.3"
std::wstring TrimVersionZeros(const std::vector<int>& parts);
