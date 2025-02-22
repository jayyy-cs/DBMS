add_library(ix ix.cc)
add_dependencies(ix pfm rbfm googlelog)
target_link_libraries(ix pfm rbfm glog)