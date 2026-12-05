def _vsr_aligned_box(clip, left, top, right, bottom):
    if clip.format is None:
        raise ValueError('Spatial selections require a fixed pixel format')
    dx, dy = 1 << clip.format.subsampling_w, 1 << clip.format.subsampling_h
    return (max(0, left // dx * dx), max(0, top // dy * dy),
            min(clip.width, (right + dx - 1) // dx * dx),
            min(clip.height, (bottom + dy - 1) // dy * dy))


def _vsr_crop_box(clip, left, top, right, bottom):
    left, top, right, bottom = _vsr_aligned_box(clip, left, top, right, bottom)
    if right <= left or bottom <= top:
        raise ValueError('Crop selection is outside the input frame')
    return clip.std.CropAbs(right - left, bottom - top, left, top)


def _vsr_regions(clip, apply, shapes):
    import math
    import struct
    import ctypes
    import vapoursynth as vs

    boxes = [(x - r, y - r, x + r + 1, y + r + 1) if kind == 2 else (x, y, ex, ey)
             for kind, x, y, ex, ey, r, _ in shapes]
    boxes = [(max(0, x), max(0, y), min(ex, clip.width), min(ey, clip.height))
             for x, y, ex, ey in boxes]
    boxes = [(x, y, ex, ey) for x, y, ex, ey in boxes if x < ex and y < ey]
    if not boxes:
        return clip
    # Give the filter neighboring samples while compositing only the requested pixels.
    left, top, right, bottom = _vsr_aligned_box(
        clip, min(b[0] for b in boxes) - 32, min(b[1] for b in boxes) - 32,
        max(b[2] for b in boxes) + 32, max(b[3] for b in boxes) + 32)
    width, height = right - left, bottom - top
    tile = clip.std.CropAbs(width, height, left, top)
    filtered = apply(tile)
    if (filtered.width, filtered.height, filtered.format, filtered.fps, filtered.num_frames) != (
            width, height, tile.format, tile.fps, tile.num_frames):
        raise ValueError('Spatial filters must preserve size, pixel format, frame rate and frame count')

    fmt = tile.format
    if fmt.sample_type == vs.FLOAT:
        white = struct.pack('e' if fmt.bytes_per_sample == 2 else 'f', 1.0)
    else:
        white = ((1 << fmt.bits_per_sample) - 1).to_bytes(fmt.bytes_per_sample, 'little')
    pixel_bytes = len(white)
    mask = bytearray(width * height * pixel_bytes)
    for kind, x, y, ex, ey, radius, corner in shapes:
        y0, y1 = (y - radius, y + radius + 1) if kind == 2 else (y, ey)
        for row in range(max(top, y0), min(bottom, y1)):
            a, b = x, ex
            if kind == 2:
                span = math.isqrt(radius * radius - (row - y) ** 2)
                a, b = x - span, x + span + 1
            elif kind == 1 and corner != 4:
                distance = ey - row if corner < 2 else row - y + 1
                span = ((ex - x) * distance + ey - y - 1) // (ey - y)
                if corner % 2:
                    a = ex - span
                else:
                    b = x + span
            a, b = max(left, a), min(right, b)
            if a < b:
                start = ((row - top) * width + a - left) * pixel_bytes
                mask[start:start + (b - a) * pixel_bytes] = white * (b - a)

    gray = vs.core.query_video_format(vs.GRAY, fmt.sample_type, fmt.bits_per_sample, 0, 0)
    blank = tile.std.BlankClip(format=gray.id, length=1)
    data = (ctypes.c_char * len(mask)).from_buffer(mask)
    mask_stride = width * pixel_bytes

    def paint(n, f):
        out = f.copy()
        ptr, stride = out.get_write_ptr(0).value, out.get_stride(0)
        for row in range(height):
            ctypes.memmove(ptr + row * stride, ctypes.addressof(data) + row * mask_stride, mask_stride)
        return out

    mask_clip = blank.std.ModifyFrame(clips=blank, selector=paint) * tile.num_frames
    merged = tile.std.MaskedMerge(filtered, mask_clip)
    if left:
        merged = vs.core.std.StackHorizontal([clip.std.CropAbs(left, height, 0, top), merged])
    if right < clip.width:
        merged = vs.core.std.StackHorizontal([merged, clip.std.CropAbs(clip.width - right, height, right, top)])
    if top:
        merged = vs.core.std.StackVertical([clip.std.CropAbs(clip.width, top, 0, 0), merged])
    if bottom < clip.height:
        merged = vs.core.std.StackVertical([merged, clip.std.CropAbs(clip.width, clip.height - bottom, 0, bottom)])
    return merged
