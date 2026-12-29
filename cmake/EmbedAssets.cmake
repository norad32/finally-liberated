block()
    set(filter_file "${CMAKE_CURRENT_SOURCE_DIR}/assets/lowpass.f32le")
    set(menu_file "${CMAKE_CURRENT_SOURCE_DIR}/assets/menu.png")
    set(icon_file "${CMAKE_CURRENT_SOURCE_DIR}/assets/hicolor/128x128/apps/finally-liberated.png")

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${filter_file}"
        "${menu_file}"
        "${icon_file}"
    )

    file(SHA256 "${filter_file}" filter_hash)

    if(NOT filter_hash STREQUAL "a878ff0e6d3459cc628c0e55a6fa0c17bb6d2fb56fd5e7cbca1cb40af68ed2b6")
        message(FATAL_ERROR "Unexpected music filter in assets/lowpass.f32le")
    endif()

    # Reverse the bytes of each little-endian binary32 word for the C++ hex literal.
    file(READ "${filter_file}" filter_bytes HEX)
    string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1U,\n" filter_words "${filter_bytes}")

    configure_file(cmake/templates/music_filter.hpp.in generated/fl/music_filter.hpp @ONLY)

    foreach(image IN ITEMS menu icon)
        file(SIZE "${${image}_file}" ${image}_size)
        file(READ "${${image}_file}" image_hex HEX)
        string(REGEX REPLACE "(..)" "0x\\1," ${image}_bytes "${image_hex}")
    endforeach()

    configure_file(cmake/templates/menu.hpp.in generated/fl/menu.hpp @ONLY)
endblock()
