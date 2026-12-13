extends VBoxContainer

# 目录和参数均由服务端生成。界面只记录玩家正在查看和确认的那一行。
signal operation_requested(args:String)

var wallet:=Label.new()
var search:=LineEdit.new()
var tabs:=TabBar.new()
var choices:=ItemList.new()
var heading:=Label.new()
var plot:=preload("plot_preview.gd").new()
var detail:=RichTextLabel.new()
var execute:=Button.new()
var confirm:=Button.new()
var cancel:=Button.new()
var feedback:=Label.new()
var rows:Array=[]
var groups:Array[String]=[]
var selected:Dictionary={}
var confirming:=false
var blocked:=false

func _ready()->void:
	custom_minimum_size=Vector2(800,440)
	add_theme_constant_override("separation",12)
	var title:=Label.new()
	title.text="业务中心"
	title.add_theme_font_size_override("font_size",22)
	var header:=HBoxContainer.new()
	add_child(header)
	header.add_child(title)
	wallet.add_theme_color_override("font_color",Color("#ffdb99"))
	header.add_child(wallet)
	title.size_flags_horizontal=SIZE_EXPAND_FILL
	search.placeholder_text="搜索业务或地点"
	search.clear_button_enabled=true
	search.custom_minimum_size.x=330
	header.add_child(search)
	search.text_changed.connect(func(_value):filter_rows(true))
	tabs.clip_tabs=true
	tabs.tab_changed.connect(func(_index):show_group(true))
	add_child(tabs)
	var columns:=HBoxContainer.new()
	columns.add_theme_constant_override("separation",16)
	columns.size_flags_vertical=SIZE_EXPAND_FILL
	add_child(columns)
	choices.custom_minimum_size.x=360
	choices.allow_reselect=true
	choices.item_selected.connect(select_row)
	columns.add_child(choices)
	var info:=VBoxContainer.new()
	info.size_flags_horizontal=SIZE_EXPAND_FILL
	info.add_theme_constant_override("separation",12)
	columns.add_child(info)
	heading.add_theme_font_size_override("font_size",19)
	heading.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	info.add_child(heading)
	info.add_child(plot)
	detail.size_flags_vertical=SIZE_EXPAND_FILL
	detail.selection_enabled=true
	info.add_child(detail)
	var actions:=HBoxContainer.new()
	info.add_child(actions)
	for button in [execute,cancel,confirm]:
		button.size_flags_horizontal=SIZE_EXPAND_FILL
		button.custom_minimum_size.y=40
		actions.add_child(button)
	execute.pressed.connect(request)
	cancel.text="取消"
	cancel.pressed.connect(cancel_confirmation)
	confirm.text="确认提交"
	confirm.pressed.connect(func():
		if confirming:submit())
	feedback.autowrap_mode=TextServer.AUTOWRAP_WORD_SMART
	feedback.add_theme_color_override("font_color",Color("#ffdb99"))
	add_child(feedback)
	visibility_changed.connect(func():
		cancel_confirmation()
		if not visible and not search.text.is_empty():
			search.clear()
			filter_rows(true))
	show_group(true)

func refresh(operations:Array)->void:
	if rows==operations:return
	var first:=rows.is_empty()
	rows=operations
	filter_rows(first)

func matches(row:Dictionary)->bool:
	var query:=search.text.strip_edges()
	return query.is_empty() or query.is_subsequence_ofn(row.group+" "+row.title)

func filter_rows(auto_select:bool)->void:
	var names:Array[String]=[]
	for row in rows:
		if row.group not in names and matches(row):names.append(row.group)
	if names!=groups:
		var group:=groups[tabs.current_tab] if not groups.is_empty() else ""
		groups=names
		tabs.set_block_signals(true)
		tabs.clear_tabs()
		for title in groups:tabs.add_tab(title)
		if group in groups:tabs.current_tab=groups.find(group)
		tabs.set_block_signals(false)
	show_group(auto_select)

func show_group(auto_select:bool)->void:
	var group:=groups[tabs.current_tab] if not groups.is_empty() else ""
	var count:=0
	var index:=-1
	for row in rows:
		if row.group!=group or not matches(row):continue
		# 局部刷新，避免其他页签的倒计时打断当前页滚动。
		if count==choices.item_count:choices.add_item("")
		if choices.get_item_metadata(count)!=row:
			var label:="状态" if row.args.is_empty() else ("确认" if row.confirm else "操作")
			choices.set_item_text(count,"%s  ·  %s"%[label,row.title])
			choices.set_item_metadata(count,row)
			choices.set_item_tooltip(count,row.title)
			choices.set_item_custom_fg_color(count,Color("#a0cacd") if row.args.is_empty() else Color.WHITE)
		# 按参数和标题跟随重排。详情、费用或确认要求变动都要重新确认。
		if not selected.is_empty() and selected.group==group and selected.args==row.args and selected.title==row.title:
			index=count
		count+=1
	while choices.item_count>count:choices.remove_item(choices.item_count-1)
	if auto_select and count>0:
		index=0
		choices.get_v_scroll_bar().value=0
	if index<0:choices.deselect_all()
	elif not choices.is_selected(index):choices.select(index)
	select_row(index)

func select_row(index:int)->void:
	var row:Dictionary=choices.get_item_metadata(index) if index>=0 else {}
	if selected!=row:confirming=false
	selected=row
	plot.preview(selected.get("plot",{}))
	var empty:="未找到匹配的业务" if groups.is_empty() and not search.text.is_empty() else "请选择一项业务"
	heading.text=selected.get("title","暂无可用业务" if rows.is_empty() else empty)
	var description:String=selected.get("detail","")
	if detail.text!=description:detail.text=description
	update_buttons()

func set_transaction(busy:bool,notice:String)->void:
	if blocked==busy and feedback.text==notice:return
	feedback.text=notice
	blocked=busy
	if blocked:confirming=false
	update_buttons()

func cancel_confirmation()->void:
	confirming=false
	update_buttons()

func update_buttons()->void:
	var available:bool=not selected.is_empty() and not selected.args.is_empty()
	execute.text="核对并提交…" if selected.get("confirm",false) else "执行操作"
	execute.visible=available and not confirming
	execute.disabled=blocked or not execute.visible
	confirm.visible=confirming
	confirm.disabled=blocked or not confirming
	cancel.visible=confirming

func request()->void:
	if execute.disabled or not is_visible_in_tree():return
	if selected.confirm:
		confirming=true
		update_buttons()
	else:submit()

func submit()->void:
	if blocked or not is_visible_in_tree() or selected.is_empty() or selected.args.is_empty():return
	if selected.confirm and not confirming:return
	var args:=PackedStringArray()
	for value in selected.args:args.append(str(int(value)))
	cancel_confirmation()
	operation_requested.emit(" ".join(args))
