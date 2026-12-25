// The K-17 gunner sight marks no targets by itself: the recognition boxes made spotting a matter of looking for
// squares instead of looking at the picture. RHS draws the boxes from this handler on every frame; only the
// TMF copies of the vehicle go without them. Without boxes the stabiliser target capture has nothing to lock on to.
modded class RHS_SightTargetRecognisionInfo
{
	protected bool m_bTMF_NoBoxes;

	override void OnSightADSActivated(IEntity owner, SCR_2DSightsComponent sight)
	{
		super.OnSightADSActivated(owner, sight);

		string prefab = SCR_ResourceNameUtils.GetPrefabName(m_VehicleHullEntity);
		m_bTMF_NoBoxes = prefab.Contains("TMF_APC_K17");
	}

	override void OnSightADSPostFrame(IEntity owner, float timeSlice)
	{
		if (m_bTMF_NoBoxes)
			return;

		super.OnSightADSPostFrame(owner, timeSlice);
	}
}
