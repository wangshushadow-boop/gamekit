// 具体游戏只选择自己的发布清单，通用加载器不依赖 Nautilus。
import {loadArt as loadCatalog} from '../common/rendering/art-loader.js';
export function loadArt(){return loadCatalog(new URL('./art/catalog.json',import.meta.url));}
