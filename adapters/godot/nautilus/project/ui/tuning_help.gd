extends RefCounted
# 无逐字段注释的旧配置使用语义说明。同名资产字段共享含义。
const NOTES={
	"schema_version":"配置格式版本；加载器用它校验文档结构。",
	"label":"动作显示名称；键位设置界面使用这段文字。",
	"keys":"绑定的物理按键；数组中的任意一个按键都能触发此动作。",
	"min_distance":"最近镜头距离；限制镜头能拉近到什么位置。",
	"max_distance":"最远镜头距离；限制镜头能拉远到什么位置。",
	"zoom_speed":"滚轮缩放灵敏度；数值越大，同样的滚轮输入改变的距离越大。",
	"damping":"镜头跟随响应系数；每秒指数响应，值越大越快接近目标。",
	"focus_start":"镜头焦点过渡起点；以渲染距离计。",
	"focus_end":"镜头焦点过渡终点；与 focus_start 共同定义过渡区间。",
	"min_pitch":"镜头俯仰下限；角度以弧度计。",
	"max_pitch":"镜头俯仰上限；角度以弧度计。",
	"fit_margin":"取景留白倍率；控制自动取景时目标周围留出的空间。",
	"world_units_per_universe_unit":"宇宙显示比例；每个宇宙距离单位对应的渲染距离。",
	"point_min_px":"星球光点最小尺寸；按屏幕 CSS 像素计算。",
	"point_max_px":"星球光点最大尺寸；按屏幕 CSS 像素计算。",
	"halo_scale":"光晕尺寸倍率；用于缩放远处星球光点周围的光晕。",
	"surface_fade_start":"地表淡出起点；按镜头渲染距离计算。",
	"surface_fade_end":"地表淡出终点；超过该距离时完成地表过渡。",
	"space_fade_start":"太空视图渐显起点；按镜头渲染距离计算。",
	"space_fade_end":"太空视图渐显终点；与起点共同决定混合距离。",
	"sphere_fade_start_px":"球体渐变起点；按球体投影直径的 CSS 像素数计算。",
	"sphere_fade_end_px":"球体渐变终点；按球体投影直径的 CSS 像素数计算。",
	"checked_on":"资源核对日期；记录最近一次核对目录信息的日期。",
	"directory":"资源目录；相对于仓库根部的 assets 目录。",
	"license":"使用许可；记录原作者授予的资源使用条件。",
	"source":"资源来源；用于追溯发布页面或原始地址。",
	"files":"资源文件清单；列出此项配套文件及其来源或校验信息。",
	"file":"资源文件名；相对于该资源声明的目录。",
	"md5":"文件内容校验值；用于核对本地文件和已登记版本。",
	"url":"原始下载地址；指向这项资源登记的具体文件。",
	"pack":"所属资源包；用于识别素材来自哪一套发布包。",
	"state":"资源登记状态；表示此资源包在目录中的使用状态。",
	"id":"唯一标识；其他配置通过此标识引用该条目。",
	"repo":"来源仓库；与 commit 和 path 共同定位原始文件。",
	"commit":"来源提交；固定素材对应的仓库版本。",
	"path":"来源文件路径；定位该素材在原始仓库中的位置。",
	"blob_sha":"Git 对象校验值；用于识别来源仓库中的文件内容。",
	"size":"原始文件大小；单位为字节，用于核对资源。",
	"author":"资源作者；用于追溯来源及署名。",
	"category":"资源类别；用于组织同用途的资产。",
	"source_path":"本地源文件路径；相对于仓库根部的 assets 目录。",
	"itch_upload_id":"itch.io 上传编号；用于定位作者发布的具体下载项。",
	"archive_member":"压缩包内路径；用于定位需要取出的素材。",
	"gear":"装备编号；将外观配置对应到具体装备定义。",
	"anchor":"装备挂点；指定外观跟随角色的哪个部位。",
	"size_m":"部件尺寸；各轴长度以米计。",
	"position_m":"部件位置；相对于挂点的局部偏移，单位为米。",
	"color":"部件颜色；使用配置中的颜色值绘制装备。",
	"rotation_z_rad":"部件 Z 轴旋转；在挂点局部空间内以弧度计。",
	"asset_id":"全局资源标识；引用根资源目录登记的模型。",
	"height_m":"目标模型高度；场景中以米计。",
	"rotation_rad":"模型朝向校正；绕局部 Y 轴旋转，单位为弧度。",
	"root_bone":"根骨骼名称；用于识别角色骨架的根节点。",
	"main_hand":"主手挂点；武器模型跟随该骨骼或挂点。",
	"hand_slots":"手部挂点清单；记录装备表现需要处理的位置。",
	"hidden_nodes":"隐藏节点；加载模型时隐藏清单内的内置部件。",
	"grip_offset_m":"持握偏移；相对于武器挂点，单位为米。",
	"grip_rotation_rad":"持握角度；相对于武器挂点的旋转，以弧度计。",
	"retarget":"动作重定向方式；决定动作如何映射到目标骨架。",
	"clips":"动画片段；指定构建角色动作库时使用的片段名称。",
	"axe_blade":"斧刃扫掠端点；两个三维坐标位于武器挂点局部空间，单位为米。",
	"tool_blade":"工具扫掠端点；两个三维坐标定义参与接触检测的刃段，单位为米。",
	"charge_contact_height_m":"冲撞接触高度；用于壳角兽冲撞的几何检测，单位为米。",
	"rabbit_hurt_height_m":"兔子受击胶囊高度；单位为米，与胶囊半径共同决定受击范围。",
	"beast_hurt_height_m":"壳角兽受击胶囊高度；单位为米，与胶囊半径共同决定受击范围。"
}

static func format_tip(summary:String,detail:String)->String:
	return "概述\n%s\n\n详细\n%s"%[summary,detail]

static func field(row:Dictionary,lines:PackedStringArray)->String:
	var line:String=lines[row.line]
	var split:=line.find(" #")
	var note:=line.substr(split+2).strip_edges() if split>=0 else ""
	if note.is_empty() and row.line>0:
		var preceding:=lines[row.line-1].strip_edges()
		if preceding.begins_with("#"):note=preceding.trim_prefix("#").strip_edges()
	if str(row.path).begins_with("clip_contact_phases."):
		note="动画接触进度；0 到 1 表示从片段开始到结束，用于对齐武器接触帧。"
	elif str(row.path).begins_with("scene_assets."):
		note="场景资源引用；通过全局资源 ID 选择这个场景部件使用的素材。"
	elif split<0 and NOTES.has(row.key):
		note=NOTES[row.key]
	if note.is_empty():note="配置项 "+str(row.path)
	var chunks:=note.replace("；","，").split("，",true,1)
	var details:=str(chunks[1])+"\n" if chunks.size()>1 else ""
	if row.key=="required_tags":details+="列表里的标签必须全部满足才能开始该动作。\n"
	if row.key=="blocked_tags":details+="只要当前状态带有其中一个标签，就会阻止动作启动。\n"
	if row.key=="priority":details+="多个请求争用动作缓存时，优先级较高的请求优先保留。\n"
	return format_tip(chunks[0],details+"字段路径："+str(row.path)+"\n载入值："+str(row.value))
