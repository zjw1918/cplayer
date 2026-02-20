const vert_spv = @embedFile("shaders/video.vert.spv");
const frag_spv = @embedFile("shaders/video.frag.spv");

pub export fn cplayer_video_vert_spv_ptr() [*]const u8 {
    return vert_spv.ptr;
}

pub export fn cplayer_video_vert_spv_len() usize {
    return vert_spv.len;
}

pub export fn cplayer_video_frag_spv_ptr() [*]const u8 {
    return frag_spv.ptr;
}

pub export fn cplayer_video_frag_spv_len() usize {
    return frag_spv.len;
}
