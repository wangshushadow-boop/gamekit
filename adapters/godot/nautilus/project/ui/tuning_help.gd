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

static func group(path:String,rows:Array,notes:Dictionary)->String:
	var prefix:=path+"."
	var key:=path.get_slice(".",path.count("."))
	var list_item:=key.ends_with("]")
	var collection:=key.get_slice("[",0)
	var entries:=PackedStringArray()
	var identity:=""
	for row:Dictionary in rows:
		var field_path:String=row.path
		if not field_path.begins_with(prefix):continue
		var child:=field_path.trim_prefix(prefix)
		if "." in child:continue
		if child in ["id","item_id","definition_id","asset_id"]:
			if identity.is_empty() or child=="id":identity=str(row.draft).strip_edges().trim_prefix('"').trim_suffix('"')
		entries.append("%s · %s"%[child,str(row.search_text).get_slice("\n",2)])
	var summary:="列表条目 "+key if list_item else key+" 配置"
	var detail:="方括号内是列表下标，从 0 开始。" if list_item else "此分组包含以下直接字段。"
	var tip:String=notes.get(path,notes.get(collection,""))
	if list_item and not identity.is_empty():
		tip=notes.get(collection+"."+identity,tip)
	if tip.is_empty():tip=format_tip(summary,detail)
	if not identity.is_empty():tip+="\n\n当前标识："+identity
	if not entries.is_empty():tip+="\n\n字段\n"+"\n".join(entries)
	return tip+"\n\n分组路径："+path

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
