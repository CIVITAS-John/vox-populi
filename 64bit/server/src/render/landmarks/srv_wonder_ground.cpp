// srv_wonder_ground.cpp - ticket 5885: the painted-ground names of the wonder files (srv_wonder_ground.h). Written 2026-12-21
// for this repository (GPL-3.0-or-later); research/05-graphics-composition/wonder-placement.md 7.10.12.
#include "srv_wonder_ground.h"

#include <chrono>

#include "c5models/gr2.h"
#include "c5models/unit_mesh.h"   // ticket 5887: the file's basis for the tree cut
#include "c5r/gamefs/gamefiles.h"
#include "c5r/units/art.h"    // units::GameFilesProvider
#include "c5r/units/draw.h"   // units::loadStringDatabases

namespace srvwonders {

bool GroundNameShared(const std::string& key)
{
	// names many models use (the city's own ground, the engine's greys): never a wonder's own ground
	return key.compare(0, 8, "citybase") == 0 || key.compare(0, 7, "generic") == 0 || key.compare(0, 5, "blank") == 0 ||
	       key.compare(0, 6, "fx_blk") == 0 || key.compare(0, 11, "tree_shadow") == 0;
}

void GroundNamesOf(const c5m::FileInfo& fi, std::vector<std::string>& out)
{
	out.clear();
	for(const c5m::Mesh& m : fi.meshes)
		for(const c5m::TriGroup& g : m.groups)
		{
			if(g.material >= m.materials.size() || m.materials[g.material] < 0 ||
			   (size_t)m.materials[g.material] >= fi.materials.size())
				continue;
			const c5m::Material& mat = fi.materials[(size_t)m.materials[g.material]];
			if(mat.shader_set != "LandmarkShader")   // not LandmarkShader_Stencil (the tree cut: ticket 5887)
				continue;
			for(const c5m::TextureMap& t : mat.maps)
			{
				if(t.usage != "BaseTextureMap")
					continue;
				const std::string k = GroundNameKey(t.basename.empty() ? t.file : t.basename);
				if(k.empty() || GroundNameShared(k))
					continue;
				bool have = false;
				for(const std::string& o : out)
					have = have || o == k;
				if(!have)
					out.push_back(k);
			}
		}
}

void StencilTrianglesOf(const c5m::FileInfo& fi, float scale, std::vector<float>& out, std::string* why)
{
	out.clear();
	bool any = false;
	for(const c5m::Mesh& m : fi.meshes)
		for(const c5m::TriGroup& g : m.groups)
			if(g.material < m.materials.size() && m.materials[g.material] >= 0 &&
			   (size_t)m.materials[g.material] < fi.materials.size() &&
			   fi.materials[(size_t)m.materials[g.material]].shader_set == "LandmarkShader_Stencil")
				any = true;
	if(!any)
		return;
	c5m::UnitBasis b;
	std::string err;
	if(!c5m::unit_basis(fi, scale, b, &err))
	{
		if(why)
			*why = "basis: " + err;
		return;
	}
	for(const c5m::Mesh& m : fi.meshes)
		for(const c5m::TriGroup& g : m.groups)
		{
			if(g.material >= m.materials.size() || m.materials[g.material] < 0 ||
			   (size_t)m.materials[g.material] >= fi.materials.size() ||
			   fi.materials[(size_t)m.materials[g.material]].shader_set != "LandmarkShader_Stencil")
				continue;
			if(((uint64_t)g.tri_first + g.tri_count) * 3 > m.indices.size())
			{
				out.clear();
				if(why)
					*why = "mesh " + m.name + ": a tree-cut group's triangles lie past its indices";
				return;
			}
			for(uint32_t t = g.tri_first; t < g.tri_first + g.tri_count; ++t)
				for(int k = 0; k < 3; ++k)
				{
					const uint32_t v = m.indices[(size_t)t * 3 + (size_t)k];
					float p[4] = {0, 0, 0, 0};
					if(v >= m.vertex_count || m.read(v, "Position", p) < 3)
					{
						out.clear();
						if(why)
							*why = "mesh " + m.name + ": a tree-cut vertex without a position";
						return;
					}
					const float* L = b.L;
					out.push_back(b.A[0] + ((L[0] * p[0] + L[1] * p[1]) + L[2] * p[2]));
					out.push_back(b.A[1] + ((L[3] * p[0] + L[4] * p[1]) + L[5] * p[2]));
					out.push_back(b.A[2] + ((L[6] * p[0] + L[7] * p[1]) + L[8] * p[2]));
				}
		}
}

c5r::Status ReadWonderGroundNames(const c5r::gamefs::GameFiles& files, const std::vector<std::string>& gr2,
                                  std::vector<std::vector<std::string>>& out, GroundReadReport* rep,
                                  const std::vector<float>* scales, std::vector<std::vector<float>>* stencils)
{
	const auto t0 = std::chrono::steady_clock::now();
	out.assign(gr2.size(), std::vector<std::string>());
	if(stencils)
		stencils->assign(gr2.size(), std::vector<float>());
	GroundReadReport r;
	c5m::StringDatabase strings;
	c5r::units::GameFilesProvider prov(files);
	const c5r::units::UnitStatus us = c5r::units::loadStringDatabases(files.names(), prov, strings);
	if(!us.ok())
	{
		if(rep)
			*rep = r;
		return c5r::Status::fail(c5r::Err::BadLayout, "string databases: " + us.str());
	}
	for(size_t i = 0; i < gr2.size(); ++i)
	{
		if(gr2[i].empty())
			continue;
		std::vector<uint8_t> bytes;
		if(!files.exists(gr2[i]) || !files.read(gr2[i], bytes).ok())
		{
			r.unreadable++;
			if(r.firstProblem.empty())
				r.firstProblem = gr2[i] + ": not readable";
			continue;
		}
		c5m::FileInfo fi;
		c5m::Error e;
		if(!c5m::read_gr2(bytes.data(), bytes.size(), &strings, fi, &e))
		{
			r.unreadable++;
			if(r.firstProblem.empty())
				r.firstProblem = gr2[i] + ": " + c5m::err_name(e.code) + " " + e.what;
			continue;
		}
		r.read++;
		GroundNamesOf(fi, out[i]);
		r.withGround += out[i].empty() ? 0 : 1;
		r.names += (uint32_t)out[i].size();
		if(stencils)
		{   // ticket 5887: the tree cut, in the frame the tapped rows take
			std::string why;
			const float sc = scales && i < scales->size() ? (*scales)[i] : 1.0f;
			StencilTrianglesOf(fi, sc, (*stencils)[i], &why);
			if(!why.empty() && r.firstProblem.empty())
				r.firstProblem = gr2[i] + ": " + why;
			r.withStencil += (*stencils)[i].empty() ? 0 : 1;
			r.stencilTriangles += (uint32_t)((*stencils)[i].size() / 9);
		}
	}
	r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	if(rep)
		*rep = r;
	return c5r::Status::Ok();
}

}  // namespace srvwonders
