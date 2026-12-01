idf_component_register(
    SRCS "panel_face.c" "face_art.c" "face_motion.c" "face_reaction.c" "face_rig.c" "face_renderer.c" "face_clip.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES board display
)
