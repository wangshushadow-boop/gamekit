extends RefCounted

static func data_root()->String:
	# 导出后 C++ 的文件系统读取 exe 旁的数据目录；编辑器工程使用构建时复制的模板。
	return ProjectSettings.globalize_path("res://data") if OS.has_feature("editor") else OS.get_executable_path().get_base_dir().path_join("data")
