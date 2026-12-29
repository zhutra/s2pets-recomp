file(REMOVE_RECURSE "${TO}")
foreach(file
        GameSettings/G4OE69.ini
        GC/dsp_coef.bin
        GC/font_japanese.bin
        GC/font_western.bin
        Resources/OSD_Font.ttf
        Shaders/default_pre_post_process.glsl)
    get_filename_component(folder "${TO}/${file}" DIRECTORY)
    file(COPY "${FROM}/${file}" DESTINATION "${folder}")
endforeach()
