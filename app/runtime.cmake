foreach(file IN LISTS files)
    file(COPY "${file}" DESTINATION "${destination}")
endforeach()
