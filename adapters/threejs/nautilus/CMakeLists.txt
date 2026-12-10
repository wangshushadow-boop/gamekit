# 网页只加载渲染资源。权威世界和所有存档始终由独立服务端维护。
set(web_client "${GAMEKIT_WEB_SITE_DIR}/nautilus")
foreach(retired nautilus.js nautilus.wasm nautilus-client.js planet-menu.js tuning.js
        star-map.js combat-pose.js input/mouse.js ui/layout-smoke.cjs ui/character-panel.js
        ui/character-preview.js ui/home-panel.js ui/icons.js ui/layout.js ui/responsive.css)
    file(REMOVE "${web_client}/${retired}")
endforeach()
foreach(file index.html style.css main.js motion-channel.js view.js planet-view.js art.js weather-view.js camera.js universe-view.js planet-lod.mjs config/camera.yaml character-visual.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${web_client}/${file}" COPYONLY)
endforeach()
configure_file("${GAMEKIT_ROOT}/games/nautilus/config/gear_visual.yaml" "${web_client}/config/gear_visual.yaml" COPYONLY)
