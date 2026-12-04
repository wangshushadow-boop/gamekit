extends PanelContainer
# F7 只读性能面板；250ms 刷新一次，不参与模拟或资源分配。
var label:=Label.new()
var elapsed:float=0
var samples:Array[float]=[]
func _ready()->void:
	set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_LEFT)
	offset_left=12
	offset_right=340
	offset_top=-460
	offset_bottom=-32
	mouse_filter=Control.MOUSE_FILTER_IGNORE
	label.mouse_filter=Control.MOUSE_FILTER_IGNORE
	label.add_theme_font_size_override("font_size",13)
	add_child(label)
	set_enabled(false)

func set_enabled(value:bool)->void:
	visible=value
	# 渲染计时只在诊断面板打开时开启，headless/不支持的驱动可能返回 0。
	RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(),value)
	samples.clear()
	elapsed=0
	label.text="性能诊断 · F7"

func sample(p:Dictionary,delta:float,lod:Dictionary={},animation:Dictionary={},adapter:Dictionary={})->void:
	if p.is_empty():return
	var phases:Array=p.get("phases",[])
	if phases.size()!=6:return
	var total:float=0
	for ms in phases:total+=float(ms)
	if int(p.steps)>0:
		samples.append(total)
		if samples.size()>240:samples.pop_front()
	elapsed+=delta
	if elapsed<.25:return
	elapsed=0
	var ordered:Array[float]=samples.duplicate()
	ordered.sort()
	var p95:float=0
	var p99:float=0
	if not ordered.is_empty():
		p95=ordered[clampi(ceili(ordered.size()*.95)-1,0,ordered.size()-1)]
		p99=ordered[clampi(ceili(ordered.size()*.99)-1,0,ordered.size()-1)]
	label.text="性能诊断 · F7\nFPS %d | 模拟步 %d\n逻辑 %.2f ms | P95 %.2f / P99 %.2f ms\n动作 %.2f | 移动 %.2f | 战斗 %.2f ms\nNPC %.2f | 世界 %.2f | 索引 %.2f ms\n查询 %d | 候选 %d / 全量 %d\n决策 %d | 感知 %d | 重建 %d\n积余 %.2f ms | 丢弃 %.2f ms" % [
		Engine.get_frames_per_second(),p.steps,total,p95,p99,phases[0],phases[1],phases[2],phases[3],phases[4],phases[5],
		p.queries,p.candidates,p.full_candidates,p.decisions,p.perceptions,p.rebuilds,p.backlog_ms,p.dropped_ms]
	var simulation_counts:Array=lod.get("counts",[])
	var animation_counts:Array=animation.get("counts",[])
	if simulation_counts.size()==3:
		label.text+="\n模拟 LOD 0/1/2：%d / %d / %d\n远端执行 %d | 推迟 %d" % [simulation_counts[0],simulation_counts[1],simulation_counts[2],lod.far_updates,lod.far_deferred]
	if animation_counts.size()==4:
		label.text+="\n动画 LOD 0/1/2/3：%d / %d / %d / %d\n采样 %d | 推迟 %d | 调度/手动 %.2f ms" % [animation_counts[0],animation_counts[1],animation_counts[2],animation_counts[3],animation.samples,animation.deferred,animation.manual_ms]
	if not adapter.is_empty():
		label.text+="\n快照 %.2f | HUD %.2f ms\n场景 %.2f | 角色 %.2f ms\n渲染 Draw Calls %d | 可见物体 %d" % [adapter.snapshot_ms,adapter.hud_ms,adapter.view_ms,adapter.actors_ms,Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),Performance.get_monitor(Performance.RENDER_TOTAL_OBJECTS_IN_FRAME)]
		label.text+="\n静态批次 %d | 实例 %d | 空闲池 %d/%d" % [adapter.get("batches",0),adapter.get("instances",0),adapter.get("arrow_pool",0),adapter.get("effect_pool",0)]
		var viewport_rid:RID=get_viewport().get_viewport_rid()
		var cpu_ms:float=RenderingServer.viewport_get_measured_render_time_cpu(viewport_rid)
		var gpu_ms:float=RenderingServer.viewport_get_measured_render_time_gpu(viewport_rid)
		label.text+="\n渲染 CPU %s | GPU %s ms" % ["%.2f"%cpu_ms if cpu_ms>0 else "N/A","%.2f"%gpu_ms if gpu_ms>0 else "N/A"]
