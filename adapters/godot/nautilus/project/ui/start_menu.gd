extends Control
const NautilusTheme=preload("res://ui/skin.gd")
const PLANETS=preload("res://ui/planets.svg")
const TYPES=["森林","海洋","沙漠","冰雪"]
const NOTES=["森林与河谷 · 木材丰富","岛屿与水域 · 海洋风光","沙丘与绿洲 · 石料丰富","雪原与山脉 · 寒带风光"]

signal home_requested(seed:int,style:int)
signal continue_requested
var title:=NautilusTheme.label("选择你的星球",28)
var continue_button:=Button.new()
var seed_box:=SpinBox.new()
var replace_dialog:=ConfirmationDialog.new()
var selected_style:=1
var cards:Array[Button]=[]

func _ready()->void:
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	var gradient:=GradientTexture2D.new()
	gradient.gradient=Gradient.new()
	gradient.gradient.colors=PackedColorArray([Color("#557a91"),Color("#182d48")])
	gradient.fill=GradientTexture2D.FILL_RADIAL
	gradient.fill_from=Vector2(.5,.15)
	gradient.fill_to=Vector2(1,.87)
	var background:=TextureRect.new()
	background.texture=gradient
	background.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
	add_child(background)
	background.set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	var center:=CenterContainer.new()
	add_child(center)
	center.set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	var card:=PanelContainer.new()
	card.add_theme_stylebox_override("panel",NautilusTheme.box(Color("#fff6e3"),24,24,Color("#fff7e8"),10))
	center.add_child(card)
	var form:=VBoxContainer.new()
	form.add_theme_constant_override("separation",14)
	card.add_child(form)
	form.add_child(title)
	form.add_child(NautilusTheme.label("选择生态风格，山脉、水系与资源将由 Seed 随机生成。",15))
	var options:=HBoxContainer.new()
	options.add_theme_constant_override("separation",10)
	form.add_child(options)
	for i in TYPES.size():
		var choice:=Button.new()
		choice.custom_minimum_size=Vector2(148,158)
		choice.tooltip_text=TYPES[i]+"星球"
		choice.pressed.connect(select_style.bind(i+1))
		options.add_child(choice)
		cards.append(choice)
		var content:=VBoxContainer.new()
		choice.add_child(content)
		content.set_anchors_and_offsets_preset(PRESET_FULL_RECT)
		content.alignment=BoxContainer.ALIGNMENT_CENTER
		content.mouse_filter=MOUSE_FILTER_IGNORE
		var orb:=AtlasTexture.new()
		orb.atlas=PLANETS
		orb.region=Rect2(i*96,0,96,96)
		var picture:=TextureRect.new()
		picture.texture=orb
		picture.expand_mode=TextureRect.EXPAND_IGNORE_SIZE
		picture.stretch_mode=TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		picture.custom_minimum_size=Vector2(80,80)
		picture.mouse_filter=MOUSE_FILTER_IGNORE
		content.add_child(picture)
		content.add_child(NautilusTheme.label(TYPES[i]+"星球",19))
		content.add_child(NautilusTheme.label(NOTES[i],12))
	var row:=HBoxContainer.new()
	row.alignment=BoxContainer.ALIGNMENT_CENTER
	form.add_child(row)
	row.add_child(NautilusTheme.label("生成 Seed",16))
	seed_box.max_value=4294967295
	seed_box.custom_minimum_size.x=165
	seed_box.value=randi()
	row.add_child(seed_box)
	var reroll:=Button.new()
	reroll.text="随机 Seed"
	reroll.pressed.connect(func():seed_box.value=randi())
	row.add_child(reroll)
	continue_button.text="继续上次游戏"
	continue_button.pressed.connect(continue_requested.emit)
	row.add_child(continue_button)
	var lan:=Button.new()
	lan.text="局域网双人"
	lan.pressed.connect(func():get_tree().change_scene_to_file("res://lan/client.tscn"))
	row.add_child(lan)
	replace_dialog.title="重新创建家园"
	replace_dialog.dialog_text="创建新家园会覆盖当前进度。要继续吗？"
	replace_dialog.ok_button_text="覆盖并创建"
	replace_dialog.confirmed.connect(create_home)
	add_child(replace_dialog)

func select_style(style:int)->void:
	selected_style=style
	if continue_button.visible: replace_dialog.popup_centered()
	else: create_home()

func create_home()->void:
	seed_box.apply()
	home_requested.emit(int(seed_box.value),selected_style)
