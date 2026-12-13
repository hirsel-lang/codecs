# YUV conversion, scaling and rotation

The kernels operate on packed I420, NV12, NV21 and P010 buffers. Chroma
dimensions round up. RGB output uses RGBA or ABGR byte order and opaque alpha.
P010 uses little-endian words with the ten sample bits in the high bits. Byte
slices may start at any offset.

Conversion uses the limited-range BT.601, BT.709 or BT.2020 matrix. Filtering
uses the same fixed-point positions and sample rounding as the pinned libyuv
reference. If a column in an 8-bit box sums to more than 65,535, the
kernel uses the exact box average rounded to the nearest sample, with ties
rounded up. The conformance vectors permit one sample level of rounding
difference in the libyuv comparisons and require byte equality for rotation.

For a single padded plane, `rotate_plane` takes independent source and
destination row strides in bytes. Use one byte per luma or planar chroma
sample, two for an interleaved 8-bit pair or a P010 luma word, and four
for an interleaved P010 pair. The final row needs only its active bytes.
The function checks both layouts before writing and leaves padding untouched.
