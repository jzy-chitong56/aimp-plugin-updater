AIMP 插件更新器 1.0.0

安装
  选项 → 插件 → 安装，选择 aimp_plugin_updater-1.0.0.aimppack。
  首次装上后重启一次 AIMP，让它把插件加载进来。

使用
  选项 → 插件 → 选中「AIMP 插件更新器」→ 点“设置”。
  窗口里有：检查更新 / 更新所选 / 安装已下载。
  插件列表同时扫描 AIMP 用户目录和程序安装目录下的 Plugins，含根目录 DLL。
  检查每次都联网取目录，不做缓存。
  自动安装默认开启，也可在窗口底部取消。
  检查报告会列出实际扫描目录，便于核对安装位置。
  下载是静默的；安装交给 AIMP 官方安装器完成（不用退出 AIMP），
  多个包会逐个交：装完一个、插件目录真的变了，才交下一个。

选哪些更新
  检查完成后，有新版本的插件默认全部勾选，可以取消不想更新的一两项。
  点“更新所选”只处理勾选的行。
  检查完会有一份报告：可更新 / 已最新 / 目录里没找到 / 忽略名单 / 失败。

目录里没有的插件
  自己写的或没上架 aimp.ru 的插件，会被自动忽略，不报错、不计数。
  如果某个能搜到的插件你不想再跟，右键该行 →“不再检查此插件”，
  以后检查会跳过它；右键 →“恢复检查”可撤销。名单存在本地 updater.ini 的 [ignore]。

下载包
  存在 %AppData%\AIMP\PluginUpdater\cache（便携版在 AIMP 目录下）
  装完自动删除；下载失败 / 安装超时的包会保留，方便重试。
  “打开下载目录”看包，“清理下载”一键删干净。

语言
  右上角可切换：跟随 AIMP / 简体中文 / English。
  默认“跟随 AIMP”，AIMP 界面不是简体中文时统一用英文。
  选择记在 updater.ini 的 [general] Language。

配置
  %AppData%\AIMP\PluginUpdater\updater.ini

  自身更新源（可选）：
    [self]
    ManifestUrl=https://你的地址/updater.txt

  清单内容（ini 或 json 均可）：
    version=1.1.0
    url=https://你的地址/aimp_plugin_updater-1.1.0.aimppack
