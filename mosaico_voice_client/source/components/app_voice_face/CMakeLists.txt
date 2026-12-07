idf_component_register(SRCS "app_voice_face.c" "face_model.c" "face_status.c" "face_settings.c" "face_render.c" "assets/face_assets.c"
    INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "."
    REQUIRES esp-gsp
    EMBED_FILES "assets/mochi_pixels.bin")
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_bundle.cmake")
mosaico_gsp_add_ui_bundle(${COMPONENT_LIB} "ui/main.json")
