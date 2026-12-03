shader_type spatial;
render_mode cull_disabled, specular_disabled;

// 官方 glTF 的 JPG 不带透明通道，叶片轮廓取自同套资源的单独遮罩。
uniform sampler2D leaf_color : source_color, filter_linear_mipmap_anisotropic;
uniform sampler2D leaf_alpha : filter_linear_mipmap_anisotropic;

void fragment() {
	ALBEDO = texture(leaf_color,UV).rgb;
	ALPHA = texture(leaf_alpha,UV).r;
	ALPHA_SCISSOR_THRESHOLD = 0.42;
	ROUGHNESS = 0.9;
}
