
########### install files ###############

install(FILES zones.tab DESTINATION ${SHARE_INSTALL_DIR}/libical/zoneinfo)

install(
  DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/"
  DESTINATION ${SHARE_INSTALL_DIR}/libical/zoneinfo
  FILES_MATCHING PATTERN "*.ics"
)
