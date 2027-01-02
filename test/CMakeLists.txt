cmake_minimum_required(VERSION 3.16)
project(crosspoint_reader_tests C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.17.0
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

add_library(crosspoint_test_common INTERFACE)
target_include_directories(crosspoint_test_common INTERFACE
  ${REPO_ROOT}
  ${REPO_ROOT}/lib
  ${REPO_ROOT}/lib/Pokemon
  ${REPO_ROOT}/lib/MemoryBudget
)
target_compile_options(crosspoint_test_common INTERFACE
  -Wall
  -Wextra
  -pedantic
)
target_compile_definitions(crosspoint_test_common INTERFACE
  CROSSINK_ENABLE_POKEMON=1
)

enable_testing()
include(GoogleTest)

add_subdirectory(streaming_json_parser)
add_subdirectory(release_json_parser)
add_subdirectory(differential_rounding)
add_subdirectory(hyphenation_eval)
add_subdirectory(utf8_compose)
add_subdirectory(unique_codepoint_set)
add_subdirectory(minibidi_arabic)
add_subdirectory(combining_marks)
add_subdirectory(language_font)
add_subdirectory(baked_font)
add_subdirectory(cover_image_ref)
add_subdirectory(preview_block_locator)
add_subdirectory(text_pool)
add_subdirectory(clip_word_store)
add_subdirectory(clipping_preview)
add_subdirectory(clipping_store)
add_subdirectory(hal_file_write_anchor)
add_subdirectory(dict_layout)
add_subdirectory(reader_progress_save_debouncer)
add_subdirectory(sntp_query)
add_subdirectory(koreader_sync_http_status)
add_subdirectory(button_hint_layout)
add_subdirectory(footnote_cache)
add_subdirectory(manual_page_turn_guard)
add_subdirectory(readaloud)
add_subdirectory(audiobook)
add_subdirectory(voice_recorder)
add_subdirectory(speaker_feed)
add_subdirectory(sleep_wake_policy)
add_subdirectory(directory_iteration_result)
add_subdirectory(dictionary_lookup_policy)
add_subdirectory(reordered_width_scratch)
add_subdirectory(button_navigator)
add_subdirectory(font_cache_manager)
add_subdirectory(resident_glyph_union)
add_subdirectory(table_element_policy)
add_subdirectory(clipping_initial_selection)
add_subdirectory(deferred_reposition_state)
add_subdirectory(html_entities)
add_subdirectory(xml_parser_utils)
add_subdirectory(zip_read_result)
add_subdirectory(token_boundary)
add_subdirectory(long_text_run_flush_policy)
add_subdirectory(image_decoder_safety)
add_subdirectory(image_placement_policy)
add_subdirectory(bitmap_bw_policy)
add_subdirectory(pokemon_types)
add_subdirectory(pokemon_battle_data)
add_subdirectory(pokemon_battle)
add_subdirectory(pokemon_battle_store)
add_subdirectory(pokemon_ivev_store)
add_subdirectory(pokemon_moveset_store)
add_subdirectory(pokemon_hof_store)
add_subdirectory(pokemon_save_transfer)
add_subdirectory(nearby_sync)
add_subdirectory(pokemon_game)
add_subdirectory(pokemon_store)
add_subdirectory(pokemon_tracker)
add_subdirectory(pokemon_service)
add_subdirectory(pokemon_art_path)
add_subdirectory(pokemon_art_pack)
add_subdirectory(pokemon_ui_layout)
add_subdirectory(vanquyen_game)
add_subdirectory(vanquyen_save_transfer)
add_subdirectory(reader_menu_items)
add_subdirectory(calibre_progress)
add_subdirectory(reader_tilt_page_turn)
add_subdirectory(epub_link_return_state)
add_subdirectory(manual_page_turn_queue)
add_subdirectory(page_count_estimator)
add_subdirectory(book_page_estimate)
add_subdirectory(section_page_index)
add_subdirectory(section_persistence)
add_subdirectory(compact_table_layout)
add_subdirectory(quick_lock)
add_subdirectory(frontlight_schedule)
add_subdirectory(dark_mode_schedule)
add_subdirectory(charging_layout)
add_subdirectory(pinch_font_resize)
add_subdirectory(font_catalog_index)
add_subdirectory(ui_font_errors)
add_subdirectory(sd_card_font_intervals)
add_subdirectory(reader_font_sizes)
add_subdirectory(reader_status_bar_tap_target)
add_subdirectory(reader_status_bar_config)
add_subdirectory(date_formatting)
add_subdirectory(two_finger_swipe)
add_subdirectory(edge_slide)
add_subdirectory(tap_zones)
add_subdirectory(word_hold_actions)
add_subdirectory(press_timing)
add_subdirectory(txt_line_spacing)
add_subdirectory(pulse_planner)
add_subdirectory(plus_battery)
add_subdirectory(plus_pclk_backoff)
add_subdirectory(plus_cpu_policy)
add_subdirectory(option_popup)
add_subdirectory(sleep_image_deck)
add_subdirectory(firmware_board_tag)
add_subdirectory(ota_staging_guard)
add_subdirectory(firmware_flash_integrity)
add_subdirectory(reader_drawer_model)
add_subdirectory(reading_speed)
add_subdirectory(stable_page_navigation)
add_subdirectory(xtc_navigation)
add_subdirectory(touch_reader_preview)
add_subdirectory(dictionary_word_parts)
add_subdirectory(dictionary_lookup)
add_subdirectory(lookup_history)
add_subdirectory(ligature_guard)
add_subdirectory(chapter_html_slim_parser)
add_subdirectory(korean_line_breaking)
add_subdirectory(input_release_guard)
add_subdirectory(release_suppression)
add_subdirectory(bitmap_resample)
add_subdirectory(png_tone_mapper)
add_subdirectory(bmp_to_bmp)
add_subdirectory(jpeg_decoder)
add_subdirectory(pxc_v2)
add_subdirectory(memory_policy)
add_subdirectory(epub_grayscale)
add_subdirectory(ui_preview)
add_subdirectory(line_break_eval)
add_subdirectory(ui_symbol_fallback)
add_subdirectory(absolute_grayscale)
add_subdirectory(buffered_file)
add_subdirectory(cover_cache_writer)
add_subdirectory(percent_text)
add_subdirectory(ota_boot_switch)
add_subdirectory(http_redirect_policy)
add_subdirectory(http_downloader)
add_subdirectory(hal_file_stream)
add_subdirectory(koreader_xpath_resolver)
add_subdirectory(fs_helpers)
add_subdirectory(persistable_store_atomic)
add_subdirectory(book_reading_stats_atomic)
add_subdirectory(opds_parser)
add_subdirectory(library_text)
add_subdirectory(book_search)
add_subdirectory(library_format)
add_subdirectory(library_index_file)
add_subdirectory(content_opf_parser)
add_subdirectory(toc_spine_memo)
add_subdirectory(toc_folding)
add_subdirectory(adobe_font_obfuscation)
add_subdirectory(library_builder)
add_subdirectory(library_input_buffer)
add_subdirectory(library_recent_order)
add_subdirectory(scalable_fonts)
add_subdirectory(glyph_bitmap)
add_subdirectory(page_background)
add_subdirectory(lua_apps)
add_subdirectory(daily_reading_stats)
add_subdirectory(stats_storage)
add_subdirectory(sync_files)
add_subdirectory(sync_pending)
add_subdirectory(sync_ids)
add_subdirectory(sync_parked)
add_subdirectory(opds_server_store)
add_subdirectory(support_info)
add_subdirectory(log_retention)
add_subdirectory(screen_calibration)
add_subdirectory(keyboard_tips)
add_subdirectory(interval_selection_layout)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME CrashTaskContextRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_crash_task_context.py)
add_test(NAME CrashReportSaveRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_crash_report_save.py)
add_test(NAME CacheSafeMemcpyCheck
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_check_cache_safe_memcpy.py)
add_test(NAME EpubBookMetadataBounds
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_epub_book_metadata_bounds.py)
add_test(NAME EpubMetadataBuildIo
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_epub_metadata_build_io.py)
add_test(NAME EpubSizeBatches
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_epub_size_batches.py)
add_test(NAME PngdecRomCrcPatch
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_patch_pngdec.py)
# Needs the SdFat sources a firmware build downloads; skipped without them.
add_test(NAME SdFatPatches
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_sdfat_patches.py)
set_tests_properties(SdFatPatches PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
add_subdirectory(frontlight_settings_boot)
add_test(NAME TransferReliabilityRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_transfer_reliability.py)
add_test(NAME UsbDriveStorageRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_usb_drive_storage.py)
add_test(NAME ReaderCopyRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_reader_copy_regressions.py)
add_test(NAME WebDavGetRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_webdav_get.py)
add_test(NAME ImageProbeFramebufferRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_image_probe_framebuffer.py)
add_test(NAME UploadFailureRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_upload_cancellation.py)
add_test(NAME StorageAndBrowsingRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_storage_and_browsing_ports.py)
add_test(NAME PiccoSleepRenderLockRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_picco_sleep_render_lock.py)
add_test(NAME RecentTxtProgressRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_recent_txt_progress.py)
add_test(NAME DecodedImageRevisionRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_decoded_image_revision.py)
add_test(NAME OptimizerCacheSeedRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_optimizer_cache_seed.py)
add_test(NAME WifiAutoConnectRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_wifi_auto_connect.py)
add_test(NAME WifiScanRetryRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_wifi_scan_retry.py)
add_subdirectory(book_loading_feedback)
add_subdirectory(otf_fonts)


add_subdirectory(http_header)
add_subdirectory(swipe_delete)
add_subdirectory(touch_action_buttons)

add_test(NAME ReleaseDownloadPreparationRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_release_download_preparation.py)
add_test(NAME SleepChargeOverlayRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_sleep_charge_overlay.py)
add_test(NAME DisplaySdkCompatibilityRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_display_sdk_compatibility.py)

add_subdirectory(reading_session_journal)
add_subdirectory(reading_session_checkpoint)
add_subdirectory(protected_paths)
add_subdirectory(asset_cache_storage)
add_subdirectory(language_cache)
add_subdirectory(hyphenation_pack)
add_subdirectory(asset_catalog)
add_subdirectory(asset_download)
add_subdirectory(asset_companion_index)
add_subdirectory(asset_companion_store)
add_subdirectory(plugin_manifest_classification)
add_subdirectory(plugin_catalog_paging)
add_subdirectory(plugin_http_policy)
add_subdirectory(plugin_bundle)
add_test(NAME PluginDownloadLifecycleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_download_lifecycle.py)
add_subdirectory(plugin_picker_layout)
add_subdirectory(plugin_details)
add_subdirectory(reader_session)
add_subdirectory(reader_plugin_events)
add_subdirectory(plugin_event_outbox)
add_subdirectory(ipc_task_stack)
add_subdirectory(hal_power_manager)
add_subdirectory(hal_frontlight)
add_subdirectory(picco_slide_switch)
add_subdirectory(input_wake)
add_subdirectory(button_navigation)
add_subdirectory(button_capture)
add_subdirectory(held_release_suppression)
add_subdirectory(bluetooth_typing)
add_subdirectory(bluetooth_input)
add_subdirectory(book_list_facts)

add_test(NAME GposKerningTest
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_gpos_kerning.py)
add_test(NAME SdFontRevisionTest
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_sd_font_revision.py)
add_test(NAME LanguageBundleTest
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_language_bundle.py)
add_test(NAME ReaderRestartStatsRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_reader_restart_stats.py)
add_test(NAME ReaderStatsLatencyRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_reader_stats_latency.py)
add_test(NAME BookmarkListMemoryRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_bookmark_list_memory.py)
add_subdirectory(bookmark_store)
add_test(NAME UpstreamPortRegressions
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_upstream_ports.py)
add_test(NAME SharedBuiltinFontTables
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_shared_builtin_font_tables.py)
add_subdirectory(gif_support)
add_subdirectory(clipping_sync)
add_subdirectory(auto_sync)
add_subdirectory(progress_slots)
add_subdirectory(desk)
add_subdirectory(ai_core)
add_subdirectory(reader_notes)
add_subdirectory(usb_audio)
add_subdirectory(word_of_day)
add_subdirectory(frontlight_curve)
add_subdirectory(lua_viewport)
add_subdirectory(quote_line)
add_test(NAME PiccoDisplayIdleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_picco_display_idle.py)
add_test(NAME PluginNetworkBootRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_network_boot.py)
FetchContent_GetProperties(arduinojson)
add_test(NAME PluginJobHeapRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_plugin_job_heap.py
    --json-include ${arduinojson_SOURCE_DIR}/src)
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
  add_test(NAME TransferWebSocketRegression
    COMMAND ${NODE_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_transfer_websocket.cjs)
endif()
add_subdirectory(progress_sync)
add_test(NAME WebDavCredentialsRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_webdav_credentials.py)
add_test(NAME TlsFragmentConfigRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/test_tls_fragment_config.py)
add_test(NAME IdleTtfLookaheadGuardsTest
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_idle_ttf_lookahead.py)
add_subdirectory(xtc_parser)
add_subdirectory(mobi)
add_subdirectory(comic)
add_subdirectory(comic_convert)
add_subdirectory(content_packs)
add_subdirectory(image_zoom)

add_test(NAME EegoPanelIdleRegression
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/test/scripts/test_eego_panel_idle.py)
