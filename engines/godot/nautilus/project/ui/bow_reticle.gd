extends Control

var charge:=0.0
var last_shot:=-1
var string_sound:=AudioStreamPlayer.new()

func _ready()->void:
	mouse_filter=MOUSE_FILTER_IGNORE
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	hide()
	var wav:=AudioStreamWAV.new()
	wav.format=AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate=22050
	var pcm:=PackedByteArray()
	pcm.resize(6000)
	for i in 3000:
		var t:=float(i)/wav.mix_rate
		var sample:=(sin(TAU*390*t)+.35*sin(TAU*790*t))*exp(-34*t)*minf(t*600,1)
		pcm.encode_s16(i*2,int(sample*15000))
	wav.data=pcm
	string_sound.stream=wav
	add_child(string_sound)

func update_aim(aiming:bool,attack:Dictionary)->void:
	visible=aiming
	var fraction:=float(attack.attack_charge_phase) if aiming and bool(attack.get("projectile",false)) else 0.0
	if fraction>=1 and charge<1:
		string_sound.pitch_scale=1.4
		string_sound.volume_db=-15
		string_sound.play()
	if bool(attack.get("projectile",false)) and attack.stage in [2,3,4] and attack.serial!=last_shot:
		last_shot=attack.serial
		string_sound.pitch_scale=.82
		string_sound.volume_db=-8
		string_sound.play()
	charge=fraction
	queue_redraw()

func _draw()->void:
	var center:=size*.5
	var gap:=lerpf(12,4,charge)
	var color:=Color("#ffda72") if charge>=1 else Color.WHITE
	for axis:Vector2 in [Vector2.UP,Vector2.DOWN,Vector2.LEFT,Vector2.RIGHT]:
		var a:=center+axis*gap
		var b:=a+axis*4
		draw_line(a,b,Color("#34302a"),3,true)
		draw_line(a,b,color,1.5,true)
	draw_circle(center,1.4,color)
