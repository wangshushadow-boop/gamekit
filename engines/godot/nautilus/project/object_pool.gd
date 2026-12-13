extends RefCounted
# 空闲节点保留在原父节点下，回收时隐藏；调用方重置粒子/音频和业务 ID。
var free_nodes:Array[Node3D]=[]
var limit:int=64
func acquire(factory:Callable)->Node3D:
	while not free_nodes.is_empty():
		var node:Node3D=free_nodes.pop_back()
		if is_instance_valid(node) and not node.is_queued_for_deletion():
			node.show()
			return node
	return factory.call() as Node3D

func recycle(node:Node3D)->void:
	if not is_instance_valid(node) or node.is_queued_for_deletion():return
	node.hide()
	if free_nodes.size()<limit:free_nodes.append(node)
	else:node.queue_free()

func clear()->void:
	for node in free_nodes:
		if is_instance_valid(node):node.queue_free()
	free_nodes.clear()
