# Links OpenGL for the PS4: ps4gl (our small GL frontend, a Mesa patch) + Mesa's GL state tracker
# + zink, on top of ps4-kit's RADV and VideoOut presenter (ps4_kit_link_mesa).
# PS4_MESA_BUILD must be a Mesa build made by scripts/console/ps4/build-mesa-zink.sh.
function(ps4gl_link target)
    ps4_kit_link_mesa(${target})
    target_include_directories(${target} PRIVATE ${PS4_MESA_SRC}/src/gallium/frontends/ps4gl)
    set(gl_libs
        src/gallium/frontends/ps4gl/libps4gl.a
        src/mesa/libmesa.a src/mesa/libmesa_sse41.a
        src/gallium/drivers/zink/libzink.a src/gallium/auxiliary/libgallium.a
        src/compiler/glsl/libglsl.a src/compiler/glsl/glcpp/libglcpp.a
        src/compiler/glsl/libglsl_util.a
        src/mesa/glapi/glapi/libglapi_bridge.a src/mesa/glapi/shared-glapi/libglapi.a)
    list(TRANSFORM gl_libs PREPEND "${PS4_MESA_BUILD}/")
    # ps4-kit links everything inside one --start-group, so the order here does not matter.
    target_link_libraries(${target} PRIVATE ${gl_libs})
endfunction()
