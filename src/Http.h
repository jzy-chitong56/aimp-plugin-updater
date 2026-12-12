#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <string>

struct HttpHeaders
{
	std::wstring etag;
	std::wstring lastModified;
	long long contentLength = 0;
};

struct HttpOptions
{
	// 返回 false 表示用户取消
	std::function<bool(long long, long long)> progress;
	std::atomic<bool>* cancel = nullptr;
};

bool HttpGetText(const std::wstring& url, std::string& out, std::wstring& error, const HttpOptions& options);
bool HttpDownloadFile(const std::wstring& url, const std::wstring& path, std::wstring& error,
	const HttpOptions& options, HttpHeaders* headers = nullptr);
bool HttpGetHeaders(const std::wstring& url, HttpHeaders& headers, std::wstring& error, const HttpOptions& options);
