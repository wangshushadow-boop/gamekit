extends PanelContainer

# 联机面板只读客户端指标。业务模拟和写盘耗时由网页读取服务端。
var label:=Label.new()
var elapsed:=0.0

func _ready()->void:
	position=Vector2(16,158)
	mouse_filter=Control.MOUSE_FILTER_IGNORE
	label.mouse_filter=Control.MOUSE_FILTER_IGNORE
	label.add_theme_font_size_override("font_size",14)
	var style:=StyleBoxFlat.new()
	style.bg_color=Color(.03,.06,.08,.88)
	style.set_content_margin_all(10)
	add_theme_stylebox_override("panel",style)
	add_child(label)
	hide()

func _exit_tree()->void:
	if visible:RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(),false)

func set_enabled(value:bool,peer)->void:
	visible=value
	RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(),value)
	peer.measure=value
	peer.rx_bytes=0
	peer.tx_bytes=0
	elapsed=0
	label.text="性能诊断 · F7"

func sample(client,delta:float)->void:
	elapsed+=delta
	if elapsed<.25:return
	var peer=client.peer
	var viewport:=get_viewport().get_viewport_rid()
	var cpu:=RenderingServer.viewport_get_measured_render_time_cpu(viewport)
	var gpu:=RenderingServer.viewport_get_measured_render_time_gpu(viewport)
	label.text="性能诊断 · F7     %d FPS\n渲染 CPU %s  |  GPU %s\n绘制调用 %d  |  可见物体 %d\n收 %.1f  |  发 %.1f KiB/s"%[
		Engine.get_frames_per_second(),"%.2f ms"%cpu if cpu>0 else "—","%.2f ms"%gpu if gpu>0 else "—",
		Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),
		Performance.get_monitor(Performance.RENDER_TOTAL_OBJECTS_IN_FRAME),
		peer.rx_bytes/1024.0/elapsed,peer.tx_bytes/1024.0/elapsed]
	if int(client.latest.scene_kind)==0:
		var metrics:Dictionary=client.view.view_perf
		var animation:Dictionary=client.view.animation_budget.stats()
		label.text+="\n场景 %.2f  |  角色 %.2f ms\n静态批次 %d  |  实例 %d\n动画采样 %d  |  推迟 %d\n待确认输入 %d  |  纠偏 %.2f m"%[
			metrics.get("view_ms",0),metrics.get("actors_ms",0),metrics.get("batches",0),metrics.get("instances",0),
			animation.samples,animation.deferred,client.frame.timeline.pending.size(),client.frame.timeline.correction.length()]
	reset_size()
	peer.rx_bytes=0
	peer.tx_bytes=0
	elapsed=0
