#pragma once

#include <string>
#include <vector>

enum class TextId
{
	AppTitle,

	ColPlugin, ColLocal, ColLatest, ColStatus,

	BtnCheck, BtnUpdateSelected, BtnInstall, BtnOpenFolder, BtnOpenCache, BtnClearCache, BtnClose,

	ChkAutoCheck, ChkAutoDownload, ChkAutoInstall,

	LangLabel, LangAuto, LangZh, LangEn,

	SummaryInstalled, SummaryUpdatable, SummaryDownloaded, SummaryLastCheck,

	PhaseReady, PhaseChecking, PhaseCanceled,
	PhaseFetchingCatalog, PhasePageOf, PhaseEmptyCatalog,
	PhaseEtagCompare, PhaseSelfCheck, PhaseDownloading,
	PhaseInstallHandoff, PhaseInstallWaiting, PhaseInstallWaitHint,
	PhaseInstallDone, PhaseInstallIncomplete,
	PhaseChecked, PhaseCheckFailed, PhaseDownloaded, PhaseDownloadFailed,
	PhaseSelfScheduled, PhaseSelfScheduledHint,

	StNotInCatalog, StNo32, StNo64, StUpdateTo, StUpToDate, StUpToDateNewer,
	StLocalUnknown, StNoCatalogVersion, StClickToCompare, StFileChanged,
	StNoOnlineInfo, StDownloaded, StDownloading, StCanceled, StDownloadFailed,
	StInstalledByAimp, StIgnored,

	SelfName, SelfNoSource, SelfNotChecked,

	MsgNoDownloadPending, ConfirmInstall, MsgSelfWillClose, MsgSelectPlugin, MsgNoCheckedUpdate,
	ConfirmClearCache, MsgCacheEmpty, MsgCacheCleared,
	ConfirmCloseWhileBusy,

	ErrNoDownloadUrl, ErrInstallTimeout, ErrInstallCanceled, ErrPackageMissing,
	ErrHandoffFailed, ErrNoSelfPackage, ErrSelfLaunchFailed, ErrNothingDownloaded,

	MenuIgnore, MenuRestore, MenuOpenRelease,
	ReportChecked, ReportUpdatable, ReportDownloaded, ReportLatest,
	ReportNotInCatalog, ReportIgnored, ReportFailed, ReportUnknown, ReportHint, ReportScanDirs,

	PluginShortDesc, PluginFullDesc
};

// setting: "auto" / "zh" / "en"；aimpLanguageName 来自 IAIMPServiceMUI::GetName
void InitLanguage(const std::wstring& setting, const std::wstring& aimpLanguageName);

// 重新应用语言设置（跟随 AIMP / 简体中文 / English）
void ApplyLanguageSetting(const std::wstring& setting);

// 当前设置："auto" / "zh" / "en"
std::wstring CurrentLanguageSetting();
bool IsChinese();

const wchar_t* Tr(TextId id);
std::wstring Format(TextId id, const std::vector<std::wstring>& args);
