extends RefCounted

const SEPARATOR := "｜"

# 文件头可共用同名字段说明，适合一行有多项的键位表和重复的资源清单。
static func glossary(lines:PackedStringArray)->Dictionary:
	var notes:Dictionary={}
	for line in lines:
		var text:=line.strip_edges()
		if text.is_empty():continue
		if not text.begins_with("#"):break
		var parts:=text.trim_prefix("#").strip_edges().split(SEPARATOR,true,2)
		if parts.size()==3:notes[parts[0]]=format_tip(parts[1],parts[2])
	return notes

static func format_tip(summary:String,detail:String)->String:
	return "概述\n%s\n\n详细\n%s"%[summary,detail]

static func field(row:Dictionary,lines:PackedStringArray,notes:Dictionary)->String:
	# 先使用分为两段的行尾说明；简短行注可由路径或字段词条补全。
	var line:String=lines[row.line]
	var split:=line.find(" #")
	var note:=line.substr(split+2).strip_edges() if split>=0 else ""
	if SEPARATOR not in note:
		if notes.has(row.path):return notes[row.path]
		for pattern:String in notes:
			if "*" in pattern and str(row.path).match(pattern):return notes[pattern]
		if notes.has(row.key):return notes[row.key]
	if note.is_empty() and row.line>0:
		var previous:=lines[row.line-1].strip_edges()
		if previous.begins_with("#"):note=previous.trim_prefix("#").strip_edges()
	var parts:=note.split(SEPARATOR,true,1)
	if parts.size()==2:return format_tip(parts[0],parts[1])
	return format_tip(str(row.key),note if not note.is_empty() else "此字段尚未填写说明。")

# 长段中文按窗口宽度换行，字段名和编辑框共用同一提示布局。
class TooltipLayout:
	static func popup(text:String,control:Control)->Label:
		var label:=Label.new()
		label.theme_type_variation="TooltipLabel"
		label.text=text
		label.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
		label.custom_minimum_size.x=minf(460,control.get_viewport_rect().size.x*0.8)
		return label

class FieldLabel extends Label:
	func _make_custom_tooltip(text:String)->Object:
		return TooltipLayout.popup(text,self)

class FieldEdit extends LineEdit:
	func _make_custom_tooltip(text:String)->Object:
		return TooltipLayout.popup(text,self)
