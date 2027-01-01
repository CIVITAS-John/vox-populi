/*	-------------------------------------------------------------------------------------------------------
	© 1991-2012 Take-Two Interactive Software and its subsidiaries.  Developed by Firaxis Games.  
	Sid Meier's Civilization V, Civ, Civilization, 2K Games, Firaxis Games, Take-Two Interactive Software 
	and their respective logos are all trademarks of Take-Two interactive Software, Inc.  
	All other marks and trademarks are the property of their respective owners.  
	All rights reserved. 
	------------------------------------------------------------------------------------------------------- */
#pragma once

#ifndef CIV5_CITY_CONNECTIONS_H
#define CIV5_CITY_CONNECTIONS_H

class CvPlayer;

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//  CLASS:      CvCityConnections
//!  \brief		Maintains route connections for a city
//
//!  Key Attributes:
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
class CvCityConnections
{
public:
	CvCityConnections(void);
	~CvCityConnections(void);

	void Init(CvPlayer* pPlayer);
	void Reset(void);

	//// Serialization routines
	template<typename CityConnections, typename Visitor>
	static void Serialize(CityConnections& cityConnections, Visitor& visitor);
	void Read(FDataStream& kStream);
	void Write(FDataStream& kStream) const;

	void Update(void);
	// Vox Deorum: identify the capital the cached city flags refer to without rebuilding routes.
	int GetConnectionCapitalID() const { return m_iConnectionCapitalID; }
	void SetDirty(void);

	//we don't only connect or own cities but also some others (eg for quests)
	std::vector<int> GetPlotsToConnect();

	enum CityConnectionTypes
	{
		CONNECTION_NONE = 0,
		CONNECTION_ROAD = 1,
		CONNECTION_RAILROAD = 2,
		CONNECTION_ANY_LAND = 3,
		CONNECTION_HARBOR = 4,
		CONNECTION_INDUSTRIAL_HARBOR = 8,
		CONNECTION_ANY_WATER = 12,
		CONNECTION_AIRPORT = 16,
		CONNECTION_ANY_INDIRECT = 28,
		CONNECTION_ANY = 31
	};

	//cities may be connected to other players as well, so we store a pair of owner and id
	typedef std::map<pair<int,int>,CityConnectionTypes> SingleCityConnectionStore;
	typedef std::map<int,SingleCityConnectionStore> AllCityConnectionStore;
	typedef std::vector<int> PlotIndexStore;

	bool IsPlotCityConnection(const CvPlot* pPlot, bool bIndustrial) const;
	int GetNumCityConnectionPlot(bool bIndustrial = false) const;
	// Vox Deorum: return the cached land connection plots for RL recording.
	const PlotIndexStore& VoxRlGetCityConnectionPlots() const { return m_plotsWithConnectionToCapital; }
	// Vox Deorum: expose the last route update's origin plots without refreshing the cache.
	const PlotIndexStore& VoxRlGetCachedOriginPlots() const { return m_plotIdsToConnect; }
	// Vox Deorum: expose the cached route flags used to record sealift water groups.
	const AllCityConnectionStore& VoxRlGetCachedConnections() const { return m_connectionState; }
	bool AreCitiesDirectlyConnected( const CvCity* pCityA, const CvCity* pCityB, CityConnectionTypes eConnectionType );
	const SingleCityConnectionStore& GetDirectConnectionsFromCity(const CvCity* pOrigin);

	//---------------------------------------PROTECTED MEMBER VARIABLES---------------------------------
protected:

	void UpdatePlotsToConnect(void);
	void UpdateRouteInfo(void);
	void CheckPlotRouteStateChanges(PlotIndexStore& lastState, PlotIndexStore& newState);
	CityConnectionTypes GetConnectionState( const CvCity* pCityA, const CvCity* pCityB ) const;

	AllCityConnectionStore m_connectionState;
	PlotIndexStore m_plotsWithConnectionToCapital;
	PlotIndexStore m_plotsWithIndustrialConnectionToCapital;
	PlotIndexStore m_plotIdsToConnect;
	std::vector<BuildingTypes> m_aBuildingsAllowWaterRoutes; //this is not about trade routes but city connections
	std::vector<BuildingTypes> m_aBuildingsAllowIndustrialWaterRoutes; //this is not about trade routes but city connections
	std::vector<BuildingTypes> m_aBuildingsAllowAirRoutes;
	CvPlayer* m_pPlayer;
	// Vox Deorum: transient cache provenance, unknown on load until routes are counted.
	int m_iConnectionCapitalID;
	bool m_bDirty;
	//saved as the last entry of m_plotIdsToConnect when the lists were counted (no plot has a negative index)
	// Vox Deorum: an enum needs no definition outside the class. push_back() takes a reference, so VP64's static const int might not link.
	enum { SAVED_AS_COUNTED = -1 };
	SingleCityConnectionStore dummy;
};

FDataStream& operator>>(FDataStream&, CvCityConnections::CityConnectionTypes&);
FDataStream& operator<<(FDataStream&, const CvCityConnections::CityConnectionTypes&);

FDataStream& operator>>(FDataStream&, CvCityConnections&);
FDataStream& operator<<(FDataStream&, const CvCityConnections&);

#endif //CIV5_BUILDER_TASKING_AI_H
