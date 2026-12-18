# Inviwo Qt Editor
project(inviwo-qteditor)

# Add MOC files
set(MOC_FILES
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/connectiondraghelper.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialogscene.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdraghelper.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkannotationgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkeditor.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processordraghelper.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processormimedata.h
)
if(NOT EMSCRIPTEN)
    list(APPEND MOC_FILES
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/consolewidget.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/inviwomainwindow.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/subpropertyselectiondialog.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/verticallabel.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/welcomewidget.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/workspacegridview.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/workspacetreemodel.h
        ${IVW_INCLUDE_DIR}/inviwo/qt/editor/workspacetreeview.h
    )
endif()

# Add header files
set(HEADER_FILES
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/annotationswidget.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/connectiongraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/dataopener.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/editorgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/editorsettings.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/editorutils.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/fileassociations.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/helpwidget.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/inviwoaboutwindow.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/inviwoqteditordefine.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/lineediteventfilter.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialog.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialogcurvegraphicsitems.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialoggraphicsitems.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialogprocessorgraphicsitems.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialogpropertygraphicsitems.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkdialog/linkdialogview.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/linkgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkannotationsqt.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkautomation.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkeditorobserver.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networkeditorview.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/networksearch.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/pilllistview.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorerroritem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorlinkgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorlistfilter.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorlistmodel.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorlistview.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorlistwidget.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorportgraphicsitem.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/processorpreview.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/resourcemanager/resourcemanagerdockwidget.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/settingswidget.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/sourcetools.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/toolsmenu.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/workspaceannotationsqt.h
    ${IVW_INCLUDE_DIR}/inviwo/qt/editor/workspacemodelroles.h
    ${MOC_FILES}
)
if(TARGET inviwo::meta)
    list(APPEND HEADER_FILES ${IVW_INCLUDE_DIR}/inviwo/qt/editor/toolsmetamenu.h)
endif()

ivw_group("Header Files" BASE ${IVW_INCLUDE_DIR}/inviwo/qt/editor/ ${HEADER_FILES})

# Add source files
set(SOURCE_FILES
    connectiondraghelper.cpp
    connectiongraphicsitem.cpp
    editorgraphicsitem.cpp
    editorutils.cpp
    helpwidget.cpp
    lineediteventfilter.cpp
    linkdialog/linkdialog.cpp
    linkdialog/linkdialogcurvegraphicsitems.cpp
    linkdialog/linkdialoggraphicsitems.cpp
    linkdialog/linkdialogprocessorgraphicsitems.cpp
    linkdialog/linkdialogpropertygraphicsitems.cpp
    linkdialog/linkdialogscene.cpp
    linkdialog/linkdialogview.cpp
    linkdraghelper.cpp
    linkgraphicsitem.cpp
    networkannotationgraphicsitem.cpp
    networkannotationsqt.cpp
    networkautomation.cpp
    networkeditor.cpp
    networkeditorobserver.cpp
    networkeditorview.cpp
    networksearch.cpp
    pilllistview.cpp
    processordraghelper.cpp
    processorerroritem.cpp
    processorgraphicsitem.cpp
    processorlinkgraphicsitem.cpp
    processorlistfilter.cpp
    processorlistmodel.cpp
    processorlistview.cpp
    processorlistwidget.cpp
    processormimedata.cpp
    processorportgraphicsitem.cpp
    processorpreview.cpp
)
if(NOT EMSCRIPTEN)
    list(APPEND SOURCE_FILES
        annotationswidget.cpp
        consolewidget.cpp
        dataopener.cpp
        editorsettings.cpp
        fileassociations.cpp
        inviwoaboutwindow.cpp
        inviwomainwindow.cpp
        resourcemanager/resourcemanagerdockwidget.cpp
        settingswidget.cpp
        sourcetools.cpp
        subpropertyselectiondialog.cpp
        toolsmenu.cpp
        verticallabel.cpp
        welcomewidget.cpp
        workspaceannotationsqt.cpp
        workspacegridview.cpp
        workspacemodelroles.cpp
        workspacetreemodel.cpp
        workspacetreeview.cpp
    )
endif()
if(TARGET inviwo::meta)
    list(APPEND SOURCE_FILES toolsmetamenu.cpp)
endif()

ivw_group("Source Files" ${SOURCE_FILES})

if(NOT EMSCRIPTEN)
    # Embed the changelog entries (docs/changelog/*.md and their images) as Qt resources
    # under ":/changelog/", used by the welcome page when the source tree is not available.
    # The qrc file is generated so that new entries only require a reconfigure.
    set(IVW_CHANGELOG_DIR ${IVW_ROOT_DIR}/docs/changelog)
    file(GLOB CHANGELOG_FILES CONFIGURE_DEPENDS
        ${IVW_CHANGELOG_DIR}/*.md
        ${IVW_CHANGELOG_DIR}/images/*
    )
    set(CHANGELOG_QRC_CONTENT "<!DOCTYPE RCC>\n<RCC version=\"1.0\">\n    <qresource prefix=\"/changelog\">\n")
    foreach(file IN LISTS CHANGELOG_FILES)
        file(RELATIVE_PATH alias ${IVW_CHANGELOG_DIR} ${file})
        string(APPEND CHANGELOG_QRC_CONTENT "        <file alias=\"${alias}\">${file}</file>\n")
    endforeach()
    string(APPEND CHANGELOG_QRC_CONTENT "    </qresource>\n</RCC>\n")
    set(CHANGELOG_QRC ${CMAKE_CURRENT_BINARY_DIR}/changelog.qrc)
    file(CONFIGURE OUTPUT ${CHANGELOG_QRC} CONTENT "${CHANGELOG_QRC_CONTENT}" @ONLY)
    qt_add_resources(QRC_FILE ${CHANGELOG_QRC})
    source_group("Resource Files" FILES ${CHANGELOG_QRC} ${QRC_FILE})
endif()
source_group("CMake Files" FILES CMakeLists.txt)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg)
qt_wrap_cpp(MOCED_FILES ${MOC_FILES})

source_group("MOC Files" FILES ${MOCED_FILES})
add_library(inviwo-qteditor)
add_library(inviwo::qteditor ALIAS inviwo-qteditor)

target_sources(inviwo-qteditor
    PUBLIC
    FILE_SET HEADERS
    TYPE HEADERS
    BASE_DIRS ${IVW_INCLUDE_DIR}
    FILES
        ${HEADER_FILES}
    PRIVATE
        ${SOURCE_FILES} ${MOCED_FILES} ${QRC_FILE} CMakeLists.txt
)

target_link_libraries(inviwo-qteditor PUBLIC 
    inviwo::core 
    inviwo::qtapplicationbase
    inviwo::module::qtwidgets
    Qt6::Core 
    Qt6::Gui 
    Qt6::Widgets 
    Qt6::Svg
)
if(NOT EMSCRIPTEN)
    find_package(Qt6 REQUIRED COMPONENTS SvgWidgets)
    find_package(md4c CONFIG REQUIRED)
    target_link_libraries(inviwo-qteditor PUBLIC Qt6::SvgWidgets md4c::md4c-html)
endif()

if(TARGET inviwo::meta)
    target_link_libraries(inviwo-qteditor PUBLIC inviwo::meta)
    target_compile_definitions(inviwo-qteditor PRIVATE IVW_INVIWO_META)
endif()

# Define defintions
ivw_define_standard_definitions(IVW_QTEDITOR inviwo-qteditor)
ivw_define_standard_properties(QT inviwo-qteditor)

# Optimize compilation with pre-compilied headers
ivw_compile_optimize_on_target(inviwo-qteditor)
ivw_deploy_qt(inviwo-qteditor)
ivw_default_install_targets(inviwo-qteditor)
ivw_register_license_file(NAME "DocumentWindow" MODULE QtWidgets
    URL "https://wiki.qt.io/Assigning_a_file_type_to_an_Application_on_Windows"
    TYPE "Simplified BSD License"
    FILES ${IVW_INCLUDE_DIR}/inviwo/qt/editor/fileassociations.license.txt
)
