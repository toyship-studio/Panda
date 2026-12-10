# What Fern does, one file each: a window and what it reports, a request over HTTP, a watch over a
# folder. They are desktop programs run from a terminal.

add_executable(FernWindowExample Window.cpp)
target_link_libraries(FernWindowExample PRIVATE Fern)

add_executable(FernHttpExample Http.cpp)
target_link_libraries(FernHttpExample PRIVATE Fern)

add_executable(FernWatchExample Watch.cpp)
target_link_libraries(FernWatchExample PRIVATE Fern)
