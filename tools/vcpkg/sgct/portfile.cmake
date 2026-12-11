
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO sgct/sgct
    REF af1afeccfef2b6c6028ff3e3c4995273ef8a147f
    SHA512 14bacd03f35e06e50374aa564f6c5f2e106112fcb5ff587193aac784036ceffd1dc84ede3563c187532318a836e735ab62f5b3e88120c00b1d4672f37056f449
    HEAD_REF master
    PATCHES fix-tracy-gpu-zones.patch
)

vcpkg_check_features(OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    FEATURES
        spout2         SGCT_SPOUT_SUPPORT
        tracy          SGCT_TRACY_SUPPORT
)

vcpkg_cmake_configure(
    SOURCE_PATH ${SOURCE_PATH}
    OPTIONS
        -DSGCT_BUILD_TESTS=OFF
        -DSGCT_BUILD_CALIBRATOR=OFF
        -DSGCT_ENABLE_EDIT_CONTINUE=OFF
        -DSGCT_MEMORY_PROFILING=OFF
        ${FEATURE_OPTIONS}
)

vcpkg_cmake_install()
vcpkg_copy_pdbs()
vcpkg_cmake_config_fixup(CONFIG_PATH share/sgct) 

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.md")
