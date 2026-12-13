# 网页只加载渲染资源。权威世界和所有存档始终由独立服务端维护。
set(web_client "${GAMEKIT_WEB_SITE_DIR}/nautilus")
foreach(retired motion-channel.js nautilus.js nautilus.wasm nautilus-client.js planet-menu.js tuning.js
        star-map.js combat-pose.js input/mouse.js ui/layout-smoke.cjs ui/character-panel.js
        ui/character-preview.js ui/home-panel.js ui/icons.js ui/layout.js ui/responsive.css)
    file(REMOVE "${web_client}/${retired}")
endforeach()
foreach(file index.html style.css main.js input.mjs live-rules.mjs session-requests.js cartesian-view.js view.js planet-view.js art.js weather-view.js camera.js universe-view.js planet-lod.mjs config/camera.yaml config/webrtc.json character-visual.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${web_client}/${file}" COPYONLY)
endforeach()
configure_file("${GAMEKIT_ROOT}/games/nautilus/config/presentation.yaml" "${web_client}/config/presentation.yaml" COPYONLY)
configure_file("${GAMEKIT_ROOT}/games/nautilus/config/input.yaml" "${web_client}/config/input.yaml" COPYONLY)
# 原生 flatc 生成浏览器绑定。工具及 npm 依赖由环境准备，构建过程保持离线。
find_program(NAUTILUS_FLATC flatc REQUIRED NO_CMAKE_FIND_ROOT_PATH)
set(wire_dir "${GAMEKIT_ROOT}/build/web/wire")
set(wire_schema "${GAMEKIT_ROOT}/games/nautilus/network/game.fbs")
add_custom_command(OUTPUT "${web_client}/rtc-session.js"
    COMMAND "${NAUTILUS_FLATC}" --ts -o "${wire_dir}/generated" "${wire_schema}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/rtc-session.ts" "${wire_dir}/rtc-session.ts"
    COMMAND "${wire_dir}/node_modules/.bin/esbuild" "${wire_dir}/rtc-session.ts" --bundle --format=esm "--outfile=${web_client}/rtc-session.js"
    DEPENDS "${wire_schema}" "${CMAKE_CURRENT_SOURCE_DIR}/rtc-session.ts" VERBATIM)
add_custom_target(nautilus_web_protocol ALL DEPENDS "${web_client}/rtc-session.js")
