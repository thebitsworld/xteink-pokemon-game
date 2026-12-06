add_executable(AiCoreTest
  test_ai.cc
  ${REPO_ROOT}/lib/AiCore/ai_proto.cc
  ${REPO_ROOT}/lib/AiCore/ai_cache.cc
  ${REPO_ROOT}/lib/AiCore/ai_reader.cc
  ${REPO_ROOT}/lib/AiCore/ai_json.cc
  ${REPO_ROOT}/lib/AiCore/ai_json_lite.cc
  ${REPO_ROOT}/lib/AiCore/ai_tool_text.cc
)

target_include_directories(AiCoreTest PRIVATE
  ${REPO_ROOT}/lib/AiCore
)

add_test(NAME AiCoreTest COMMAND AiCoreTest)
