modded class RHS_WeaponDeviceDisplay
{
	//------------------------------------------------------------------------------------------------
	// The corner label naming the light/laser of the weapon in hands is the only thing this display
	// draws. RHS hides the root on start and shows it from here each frame, so not running the update
	// keeps it hidden and skips the per-frame device lookup. Devices and their keys stay as RHS made them.
	override protected void UpdateValues(IEntity owner, float timeSlice)
	{
		if (m_wRoot && m_wRoot.IsVisible())
			m_wRoot.SetVisible(false);
	}
}
