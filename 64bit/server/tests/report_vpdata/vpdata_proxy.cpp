// vpdata_proxy.cpp - the proxy's side of ticket 5938's test (test_report_vpdata.py): writes one report as the proxy does for an
// installed folder. SPDX-License-Identifier: GPL-3.0-or-later
//   vpdata_proxy.exe <the (1) folder, with vpproxy.ini> <reports root>
// The settings go the proxy's way (proxy_rt.cpp ReadConfig): the ini through ProxyLogic::ParseSettings, its vp_release and
// vp_modinfo with the folder to ProxyReport::SetVpData, then ProxyReport::Write. Built with proxy_report.cpp, proxy_session.cpp,
// proxy_pack.cpp and proxy_rt_logic.cpp in the proxy's toolchain (clang-cl -m32, VC9 headers). Exit 0 when the report is written.
#include "proxy_report.h"
#include "proxy_rt_logic.h"
#include "proxy_session.h"
#include "proxy_u8.h"
#include <stdio.h>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	const std::string cp = ProxySession::Utf8(ProxySession::Widen(argv[1])), ini = cp + "\\vpproxy.ini";
	std::string text;
	FILE* f = NULL;
	const bool found = U8::OpenFile(&f, ini, "rb") == 0 && f;
	if (found)
	{
		char b[4096];
		size_t n;
		while ((n = fread(b, 1, sizeof(b), f)) > 0) text.append(b, n);
		fclose(f);
	}
	ProxyLogic::Settings s;
	ProxyLogic::ParseSettings(text, found, ini, cp, cp, s);
	ProxyReport::SetVpData(cp, s.vpRelease, s.vpModinfo);
	ProxyReport::Input in;
	in.stage = "server-death";
	in.code = "test";
	in.modsWhy = "a test";
	std::wstring dir;
	std::vector<std::string> lines;
	const bool ok = ProxyReport::Write(in, ProxySession::Widen(argv[2]), &dir, &lines);
	for (size_t i = 0; i < lines.size(); ++i) printf("%s\n", lines[i].c_str());
	return ok ? 0 : 1;
}
