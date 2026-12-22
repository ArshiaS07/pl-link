# Frame encoder and decoder.
add_library(pl_link STATIC pl_link.c)
add_library(pl::link ALIAS pl_link)
target_include_directories(pl_link PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(pl_link PUBLIC c_std_11)
target_link_libraries(pl_link PUBLIC pl::cobs PRIVATE pl::byteorder pl::crc pl_link_warnings)

if(PROJECT_IS_TOP_LEVEL)
    pl_link_check_headers(pl::link pl_link.h)
endif()

if(PL_LINK_BUILD_TESTS)
    pl_link_add_test(test_pl_link LIBRARIES pl::link)
    pl_link_add_test(test_pl_link_errors LIBRARIES pl::link)
    pl_link_add_test(test_pl_link_frames LIBRARIES pl::link)
    pl_link_embed(test_pl_link_frames ${PROJECT_SOURCE_DIR}/vectors/frames.txt)
    pl_link_add_test(test_pl_link_streams LIBRARIES pl::link)
    pl_link_embed(test_pl_link_streams ${PROJECT_SOURCE_DIR}/vectors/streams.txt)
    pl_link_add_assert_test(test_pl_link_asserts LIBRARIES pl::link
        CASES encoder_init_null_enc encode_null_enc encode_null_dst encode_null_payload
              encoder_begin_null_enc encoder_begin_null_dst encoder_write_null_enc
              encoder_write_null_src encoder_finish_null_enc decoder_init_null_dec
              decoder_init_null_buf decoder_init_size_6 decoder_put_null_dec decoder_put_null_frame
              decoder_write_null_dec decoder_write_null_src decoder_write_null_used
              decoder_write_null_frame decoder_resync_null_dec decoder_reset_seq_null_dec
              decoder_get_stats_null_dec decoder_get_stats_null_stats)
endif()
