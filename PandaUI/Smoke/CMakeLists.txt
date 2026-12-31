# The checks of the library that need no window (context/pandaui-layout.md).

# The solver of the layout by conditions, by itself: the program is this source and the source of
# the solver with the headers of the library, and links nothing of it — no view, no window, no
# renderer.
add_executable(PandaUISolverSmoke SolverSmoke.cpp ../src/PandaUI/Layout/ConstraintSolver.cpp)
target_include_directories(PandaUISolverSmoke PRIVATE ../include)
target_link_libraries(PandaUISolverSmoke PRIVATE glm)

# The layouts on a tree of views.
add_executable(PandaUISmoke LayoutSmoke.cpp)
target_link_libraries(PandaUISmoke PRIVATE PandaUI)
