//! The driver's switch for beacon and siren. Each use moves it one step: lights, lights and siren, off.
class TCF_SpecialSignalUserAction : ScriptedUserAction
{
	[Attribute("#TCF_SpecialSignal_Lights", desc: "Name of the action while the next step is the beacon")]
	protected LocalizedString m_sLights;

	[Attribute("#TCF_SpecialSignal_Siren", desc: "Name of the action while the next step is the siren")]
	protected LocalizedString m_sSiren;

	[Attribute("#TCF_SpecialSignal_Off", desc: "Name of the action while the next step is off")]
	protected LocalizedString m_sOff;

	protected TCF_SpecialSignalComponent m_Signal;

	//------------------------------------------------------------------------------------------------
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Signal = TCF_SpecialSignalComponent.Cast(pOwnerEntity.FindComponent(TCF_SpecialSignalComponent));
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		return m_Signal && character && SCR_InteractionHandlerComponent.CanBeShownInVehicle(character, this, true, false, true);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return m_Signal && m_Signal.HasPower();
	}

	//------------------------------------------------------------------------------------------------
	//! The server sets the value, the value itself reaches the others by replication
	override bool CanBroadcastScript()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Signal)
			return;

		PlayClick(pOwnerEntity);
		m_Signal.SetSignal(m_Signal.GetNextSignal());
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		if (!m_Signal)
			return false;

		switch (m_Signal.GetNextSignal())
		{
			case TCF_ESpecialSignal.LIGHTS:
				outName = m_sLights;
				break;

			case TCF_ESpecialSignal.LIGHTS_AND_SIREN:
				outName = m_sSiren;
				break;

			default:
				outName = m_sOff;
				break;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void PlayClick(notnull IEntity car)
	{
		SoundComponent soundComponent = SoundComponent.Cast(car.FindComponent(SoundComponent));
		UserActionContext context = GetActiveContext();
		if (soundComponent && context)
			soundComponent.SoundEventOffset(SCR_SoundEvent.SOUND_VEHICLE_CLOSE_LIGHT_ON, car.CoordToLocal(context.GetOrigin()));
	}
}
