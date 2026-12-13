extends Control

# 地块坐标与服务端的地基、入口和地表采样使用同一行优先顺序。
const COLORS:=[Color("37464e"),Color("246e9b"),Color("a28875"),Color("f4bf5a"),Color("68d9bd")]
const LEGEND:=["陆地","水面","已有建筑","拟施工位置","入口"]
var plot:Dictionary={}
var terrain:Dictionary={}
var sites:Array=[]

func _ready()->void:
	custom_minimum_size=Vector2(310,133)
	hide()

func update_ground(data:Dictionary,buildings:Array)->void:
	terrain=data
	sites=buildings
	if visible:queue_redraw()

func preview(selection:Dictionary)->void:
	plot=selection
	visible=not plot.is_empty()
	if visible:queue_redraw()

func _draw()->void:
	if plot.is_empty() or terrain.is_empty():return
	var font:=get_theme_default_font()
	var region:=int(plot.region)
	var occupied:={}
	for row in sites:
		if int(row[2])==region:occupied[int(row[3])]=true
	for cell in 56:
		var x:=cell%8
		var y:=cell>>3
		var index:=region-1+y*int(terrain.width)+x
		if index<0 or index>=terrain.surfaces.size():return
		var style:=1 if terrain.surfaces[index] in [1,2] else 0
		if occupied.has(cell):style=2
		if cell in plot.cells:style=3
		if cell==int(plot.get("entrance",-1)):style=4
		var origin:=Vector2(x*22,y*19)
		draw_rect(Rect2(origin,Vector2(20,17)),COLORS[style])
		draw_string(font,origin+Vector2(0,13),str(cell),HORIZONTAL_ALIGNMENT_CENTER,20,11,
			Color("#10212c") if style>=3 else Color.WHITE)
	for i in COLORS.size():
		var at:=Vector2(196,7+24*i)
		draw_rect(Rect2(at,Vector2(13,13)),COLORS[i])
		draw_string(font,at+Vector2(21,12),LEGEND[i],HORIZONTAL_ALIGNMENT_LEFT,-1,14)
