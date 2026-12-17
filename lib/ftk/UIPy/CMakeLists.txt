set(HEADERS
    Bindings.h
    WidgetTrampoline.h)
set(HEADERS_PRIVATE)
set(SOURCE
    Action.cpp
    ActionGroup.cpp
    App.cpp
    Bellows.cpp
    Bindings.cpp
    ButtonGroup.cpp
    CheckBox.cpp
    ClipboardSystem.cpp
    ColorPopup.cpp
    ColorSlider.cpp
    ColorDot.cpp
    ColorSwatch.cpp
    ColorWidget.cpp
    ComboBox.cpp
    ConfirmDialog.cpp
    DiagWidget.cpp
    DialogSystem.cpp
    Divider.cpp
    DocumentModel.cpp
    DoubleEdit.cpp
    DoubleEditShuttle.cpp
    DoubleEditSlider.cpp
    DoubleModel.cpp
    DoubleSlider.cpp
    DrivesModel.cpp
    Event.cpp
    FileBrowser.cpp
    FileBrowserWidgets.cpp
    FloatEdit.cpp
    FloatEditShuttle.cpp
    FloatEditSlider.cpp
    FloatModel.cpp
    FloatSlider.cpp
    FlowLayout.cpp
    FileEdit.cpp
    GL.cpp
    FormLayout.cpp
    GraphWidget.cpp
    GridLayout.cpp
    GroupBox.cpp
    IButton.cpp
    IContainer.cpp
    IDialog.cpp
    ChoiceDialog.cpp
    InputDialog.cpp
    ItemButton.cpp
    IMenuPopup.cpp
    IMouseWidget.cpp
    IncButtons.cpp
    IPopup.cpp
    IWidget.cpp
    IWidgetPopup.cpp
    IWindow.cpp
    Icon.cpp
    IconSystem.cpp
    ImageWidget.cpp
    IntEdit.cpp
    IntEditShuttle.cpp
    IntEditSlider.cpp
    IntModel.cpp
    IntSlider.cpp
    Label.cpp
    LevelsSlider.cpp
    LineEdit.cpp
    LineEditModel.cpp
    ListItemsWidget.cpp
    ListWidget.cpp
    MDICanvas.cpp
    MDIMiniMap.cpp
    MDIWidget.cpp
    MainWindow.cpp
    Menu.cpp
    MenuBar.cpp
    MessageDialog.cpp
    OverlayLayout.cpp
    PieChart.cpp
    ProgressDialog.cpp
    PushButton.cpp
    RadioButton.cpp
    RecentFilesModel.cpp
    RowLayout.cpp
    ScreenshotTag.cpp
    SVGWidget.cpp
    SysLogModel.cpp
    ScrollArea.cpp
    ScrollBar.cpp
    ScrollWidget.cpp
    SearchBox.cpp
    Settings.cpp
    ShuttleWidget.cpp
    Spacer.cpp
    Splitter.cpp
    Splitter2D.cpp
    StackLayout.cpp
    Style.cpp
    TabBar.cpp
    TabWidget.cpp
    TableWidget.cpp
    TextEdit.cpp
    TextEditModel.cpp
    ToolBar.cpp
    ToolButton.cpp
    Tooltip.cpp
    WidgetOptions.cpp
    Window.cpp)

# Static. The bindings are linked by the feather_tk module and nothing else,
# so there is no API here for anything to import -- the module absorbs them.
add_library(ftkUIPy STATIC ${HEADERS} ${HEADERS_PRIVATE} ${SOURCE})
# Hidden, as the module is: the binding classes hold nanobind's types,
# which are hidden, and GCC warns about a class more visible than its
# members. Nothing here is exported anyway.
set_target_properties(ftkUIPy PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

target_include_directories(ftkUIPy PRIVATE
    ${PROJECT_SOURCE_DIR}/lib
    ${NB_DIR}/include
    ${NB_DIR}/ext/robin_map/include)

target_link_libraries(ftkUIPy PUBLIC ftkUI PRIVATE ${ftk_NANOBIND_LIBRARY})

set_target_properties(ftkUIPy PROPERTIES FOLDER lib)
set_target_properties(ftkUIPy PROPERTIES PUBLIC_HEADER "${HEADERS}")

install(TARGETS ftkUIPy
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT dev ${ftk_PYTHON_ARCHIVE_INSTALL}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION bin
    PUBLIC_HEADER DESTINATION include/ftk/UIPy COMPONENT dev)
