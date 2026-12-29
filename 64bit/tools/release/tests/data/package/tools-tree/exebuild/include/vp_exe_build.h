// Synthetic fixture of ticket 5721 (tools/release/tests/test_package_writer.py): the form of
// exebuild/include/vp_exe_build.h, with made-up builds. Not the real table.
#pragma once

#define VPEXE_KNOWN_BUILDS(B) \
	B(0, "1000001", 0x11111111u, 0x02000000u, "fixture build one, not ready") \
	B(1, "1000002", 0x22222222u, 0x03000000u, "fixture build two, ready")

inline bool VpExeBuildProductReady(int id)
{
	return id == kVpExeBuild1000002;
}
