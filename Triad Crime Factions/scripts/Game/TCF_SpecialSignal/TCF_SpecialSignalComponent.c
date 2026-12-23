//! What the driver has switched on. This value is all that travels over the network.
enum TCF_ESpecialSignal
{
	OFF,
	LIGHTS,
	LIGHTS_AND_SIREN
}

//! One glass that flashes on its own. A single beacon has one entry, a light bar one for each side.
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sSlotName")]
class TCF_SpecialSignalLamp
{
	[Attribute("Beacon", desc: "Slot of the car's SlotManagerComponent that holds the lamp. The entity in it needs a ParametricMaterialInstanceComponent")]
	string m_sSlotName;

	[Attribute("0 0.2115 -0.012", desc: "The filament, in the space of the lamp")]
	vector m_vFilament;

	[Attribute("v_reflector", desc: "Bone of the lamp's model that carries the turning mirror. Empty: nothing turns")]
	string m_sReflectorBone;

	[Attribute("0", UIWidgets.Slider, desc: "Where the mirror looks at the start, in turns. Two lamps look livelier when they are half a turn apart", params: "0 1 0.05")]
	float m_fPhase;

	[Attribute("0", desc: "The mirror turns the other way")]
	bool m_bReverse;
}

//! What one machine keeps for one lamp while it flashes
class TCF_SpecialSignalLampState
{
	TCF_SpecialSignalLamp m_Config;
	IEntity m_Entity;
	ParametricMaterialInstanceComponent m_Material;
	SCR_DamageManagerComponent m_Damage;
	TNodeId m_iReflector = -1;
	LightEntity m_Light;
	bool m_bLight;
	int m_iEmissive;
}

[EntityEditorProps(category: "GameScripted/Vehicle", description: "Blue beacon and siren of a duty car: one switch with three states, every machine flashes and sounds by itself")]
class TCF_SpecialSignalComponentClass : ScriptComponentClass
{
}

class TCF_SpecialSignalComponent : ScriptComponent
{
	[Attribute(desc: "The glasses that flash", category: "Lights")]
	protected ref array<ref TCF_SpecialSignalLamp> m_aLamps;

	[Attribute("2", UIWidgets.Slider, desc: "Turns of the mirror per second = flashes per second", params: "0.5 4 0.1", category: "Lights")]
	protected float m_fTurnsPerSecond;

	[Attribute("35", UIWidgets.Slider, desc: "Half the width of the beam in degrees. The flash is seen while the mirror looks at the viewer this closely", params: "5 90 1", category: "Lights")]
	protected float m_fBeamHalfAngle;

	[Attribute("250", UIWidgets.Slider, desc: "Glow of the glass at the height of the flash", params: "0 1000 1", category: "Lights")]
	protected int m_iEmissivePeak;

	[Attribute("1", UIWidgets.Slider, desc: "Glow of the glass while the mirror looks away", params: "0 1000 1", category: "Lights")]
	protected int m_iEmissiveRest;

	[Attribute("7", UIWidgets.Slider, desc: "Strength of the light that turns with the mirror. 0: only the glass glows", params: "0 15 0.1", category: "Lights")]
	protected float m_fLightLV;

	[Attribute("0.01 0.07 1 1", UIWidgets.ColorPicker, desc: "Colour of the light", category: "Lights")]
	protected ref Color m_LightColor;

	[Attribute("32", UIWidgets.Slider, desc: "How far the light reaches, in metres", params: "5 80 1", category: "Lights")]
	protected float m_fLightRadius;

	[Attribute("130", UIWidgets.Slider, desc: "Width of the light's cone in degrees. Its edge is soft, so it looks about half as wide", params: "20 160 1", category: "Lights")]
	protected float m_fLightConeAngle;

	[Attribute("SOUND_TCF_SIREN", desc: "Looped event of the car's sound component, heard from its sound point TCF_Siren. Empty: no siren, the switch then knows only off and lights", category: "Siren")]
	protected string m_sSirenEvent;

	// Beyond this the glass is smaller than a pixel
	protected static const float GLASS_DISTANCE = 1500;
	// The mirror itself can be made out only from close by
	protected static const float MIRROR_DISTANCE = 45;
	// A light costs far more than the glow, so only a few cars near the viewer own one
	protected static const float LIGHT_DISTANCE_ON = 120;
	protected static const float LIGHT_DISTANCE_OFF = 135;
	protected static const int LIGHTS_MAX = 6;
	protected static const float LIGHT_SLANT_MAX = 0.7; // tangent of the largest angle between the light and the car's outline
	protected static const float SIREN_CHECK_INTERVAL = 1;

	protected static int s_iLights;

	[RplProp(onRplName: "OnSignalChanged")]
	protected TCF_ESpecialSignal m_eSignal;

	protected RplComponent m_RplComponent;
	protected SoundComponent m_SoundComponent;
	protected SCR_PowerComponent m_PowerComponent;
	protected AudioHandle m_Siren = AudioHandle.Invalid;
	protected float m_fSirenCheck;
	protected float m_fTurn;
	protected ref array<ref TCF_SpecialSignalLampState> m_aStates;

	//------------------------------------------------------------------------------------------------
	//! \return what is switched on
	TCF_ESpecialSignal GetSignal()
	{
		return m_eSignal;
	}

	//------------------------------------------------------------------------------------------------
	//! \return what the switch would set next
	TCF_ESpecialSignal GetNextSignal()
	{
		if (m_eSignal == TCF_ESpecialSignal.OFF)
			return TCF_ESpecialSignal.LIGHTS;

		if (m_eSignal == TCF_ESpecialSignal.LIGHTS && !m_sSirenEvent.IsEmpty())
			return TCF_ESpecialSignal.LIGHTS_AND_SIREN;

		return TCF_ESpecialSignal.OFF;
	}

	//------------------------------------------------------------------------------------------------
	//! \return false when the car is a wreck or its battery is gone
	bool HasPower()
	{
		if (m_PowerComponent && !m_PowerComponent.HasPower())
			return false;

		SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.GetDamageManager(GetOwner());
		return !damageManager || damageManager.GetState() != EDamageState.DESTROYED;
	}

	//------------------------------------------------------------------------------------------------
	//! Sets the switch. Works on the authority only.
	//! \param[in] signal
	void SetSignal(TCF_ESpecialSignal signal)
	{
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;

		if (signal != TCF_ESpecialSignal.OFF && !HasPower())
			signal = TCF_ESpecialSignal.OFF;

		if (m_eSignal == signal)
			return;

		m_eSignal = signal;
		Replication.BumpMe();
		OnSignalChanged();
	}

	//------------------------------------------------------------------------------------------------
	//! Runs on every machine after the value has changed, also on one that has just joined
	protected void OnSignalChanged()
	{
		if (System.IsConsoleApp())
			return;

		if (m_eSignal == TCF_ESpecialSignal.OFF)
		{
			StopSiren();
			StopLamps();
			ClearEventMask(GetOwner(), EntityEvent.FRAME);
			return;
		}

		if (m_eSignal != TCF_ESpecialSignal.LIGHTS_AND_SIREN)
			StopSiren();

		// The siren starts in the next frame, together with its check
		m_fSirenCheck = 0;
		StartLamps();
		SetEventMask(GetOwner(), EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	protected void StartLamps()
	{
		if (m_aStates)
			return;

		m_aStates = {};
		SlotManagerComponent slotManager = SlotManagerComponent.Cast(GetOwner().FindComponent(SlotManagerComponent));
		if (!slotManager || !m_aLamps)
			return;

		foreach (TCF_SpecialSignalLamp lamp : m_aLamps)
		{
			EntitySlotInfo slot = slotManager.GetSlotByName(lamp.m_sSlotName);
			if (!slot)
				continue;

			TCF_SpecialSignalLampState state = new TCF_SpecialSignalLampState();
			state.m_Config = lamp;
			m_aStates.Insert(state);
			FindLamp(state, slot);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! On a client the parts of a car may arrive after the car, so this is asked again until the lamp is there
	protected bool FindLamp(notnull TCF_SpecialSignalLampState state, EntitySlotInfo slot = null)
	{
		if (state.m_Entity)
			return true;

		if (!slot)
		{
			SlotManagerComponent slotManager = SlotManagerComponent.Cast(GetOwner().FindComponent(SlotManagerComponent));
			slot = slotManager.GetSlotByName(state.m_Config.m_sSlotName);
		}

		IEntity lamp = slot.GetAttachedEntity();
		if (!lamp)
			return false;

		state.m_Entity = lamp;
		state.m_Material = ParametricMaterialInstanceComponent.Cast(lamp.FindComponent(ParametricMaterialInstanceComponent));
		state.m_Damage = SCR_DamageManagerComponent.Cast(lamp.FindComponent(SCR_DamageManagerComponent));
		if (!state.m_Config.m_sReflectorBone.IsEmpty() && lamp.GetAnimation())
			state.m_iReflector = lamp.GetAnimation().GetBoneIndex(state.m_Config.m_sReflectorBone);

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void StopLamps()
	{
		if (!m_aStates)
			return;

		foreach (TCF_SpecialSignalLampState state : m_aStates)
		{
			DropLight(state);
			SetGlow(state, 0);
		}

		m_aStates = null;
	}

	//------------------------------------------------------------------------------------------------
	protected void SetGlow(notnull TCF_SpecialSignalLampState state, int glow)
	{
		if (state.m_iEmissive == glow || !state.m_Material)
			return;

		state.m_iEmissive = glow;
		state.m_Material.SetEmissiveMultiplier(glow);
	}

	//------------------------------------------------------------------------------------------------
	protected void DropLight(notnull TCF_SpecialSignalLampState state)
	{
		if (!state.m_bLight)
			return;

		// The light is a child of the lamp and may already have gone with it
		if (state.m_Light)
			delete state.m_Light;

		state.m_bLight = false;
		s_iLights--;
	}

	//------------------------------------------------------------------------------------------------
	protected override void EOnFrame(IEntity owner, float timeSlice)
	{
		vector camera[4];
		owner.GetWorld().GetCurrentCamera(camera);
		float distance = vector.Distance(camera[3], owner.GetOrigin());

		m_fSirenCheck -= timeSlice;
		if (m_fSirenCheck <= 0)
		{
			m_fSirenCheck = SIREN_CHECK_INTERVAL;
			CheckSiren();
		}

		m_fTurn += timeSlice * m_fTurnsPerSecond;
		m_fTurn -= Math.Floor(m_fTurn);
		if (!m_aStates)
			return;

		foreach (TCF_SpecialSignalLampState state : m_aStates)
		{
			if (FindLamp(state))
				UpdateLamp(state, camera[3], distance);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateLamp(notnull TCF_SpecialSignalLampState state, vector camera, float distance)
	{
		if (distance > GLASS_DISTANCE || (state.m_Damage && state.m_Damage.GetState() == EDamageState.DESTROYED))
		{
			DropLight(state);
			SetGlow(state, 0);
			return;
		}

		float turn = m_fTurn + state.m_Config.m_fPhase;
		if (state.m_Config.m_bReverse)
			turn = -turn;

		float angle = turn * Math.PI2;
		vector beam = Vector(Math.Sin(angle), 0, Math.Cos(angle));

		// The mirror sends its beam round, so the viewer sees a flash each time it passes them
		vector toViewer = state.m_Entity.CoordToLocal(camera) - state.m_Config.m_vFilament;
		toViewer[1] = 0;
		toViewer.Normalize();
		float edge = Math.Cos(m_fBeamHalfAngle * Math.DEG2RAD);
		float flash = Math.Clamp((vector.Dot(beam, toViewer) - edge) / (1 - edge), 0, 1);
		SetGlow(state, m_iEmissiveRest + (m_iEmissivePeak - m_iEmissiveRest) * flash);

		if (state.m_iReflector != -1 && distance < MIRROR_DISTANCE)
		{
			vector mirror[4];
			mirror[0] = Vector(beam[2], 0, -beam[0]);
			mirror[1] = vector.Up;
			mirror[2] = beam;
			mirror[3] = vector.Zero;
			state.m_Entity.GetAnimation().SetBoneMatrix(state.m_Entity, state.m_iReflector, mirror);
		}

		if (distance > LIGHT_DISTANCE_OFF)
			DropLight(state);
		else if (!state.m_bLight && distance < LIGHT_DISTANCE_ON && s_iLights < LIGHTS_MAX)
			CreateLight(state);

		if (state.m_Light)
			PlaceLight(state, beam);
	}

	//------------------------------------------------------------------------------------------------
	//! The light has no shadow, so inside the car's outline it would shine through the roof into the cabin.
	//! It stands where the beam leaves that outline, and it never looks along the car's side: the edge of its cone would
	//! paint the car's own panels, which the roof keeps in the dark.
	protected void PlaceLight(notnull TCF_SpecialSignalLampState state, vector beam)
	{
		vector car[4];
		vector lamp[4];
		vector mins, maxs;
		GetOwner().GetWorldTransform(car);
		GetOwner().GetBounds(mins, maxs);
		state.m_Entity.GetWorldTransform(lamp);
		vector direction = beam.Multiply3(lamp).InvMultiply3(car);
		vector filament = state.m_Config.m_vFilament.Multiply4(lamp).InvMultiply4(car);

		float way = float.MAX;
		int side = 2;
		for (int axis = 0; axis < 3; axis += 2)
		{
			float edge;
			if (direction[axis] > 0.01)
				edge = maxs[axis];
			else if (direction[axis] < -0.01)
				edge = mins[axis];
			else
				continue;

			float wayToEdge = (edge - filament[axis]) / direction[axis];
			if (wayToEdge < way)
			{
				way = wayToEdge;
				side = axis;
			}
		}

		vector look = direction;
		float along = Math.AbsFloat(direction[side]) * LIGHT_SLANT_MAX;
		look[2 - side] = Math.Clamp(direction[2 - side], -along, along);
		look.Normalize();

		vector light[4];
		light[2] = look.Multiply3(car);
		light[1] = lamp[1];
		light[0] = light[1] * light[2];
		light[3] = (filament + direction * Math.Max(way, 0)).Multiply4(car);
		state.m_Light.SetWorldTransform(light);
	}

	//------------------------------------------------------------------------------------------------
	protected void CreateLight(notnull TCF_SpecialSignalLampState state)
	{
		if (m_fLightLV <= 0)
			return;

		state.m_Light = LightEntity.CreateLight(LightType.SPOT, 0, m_fLightRadius, m_LightColor, m_fLightLV, state.m_Entity.GetOrigin());
		if (!state.m_Light)
			return;

		state.m_Light.SetConeAngle(m_fLightConeAngle);
		state.m_Light.SetConeAngleAttenuation(0);
		state.m_Light.SetLensFlareType(LightLensFlareType.Disabled);
		state.m_Entity.AddChild(state.m_Light, -1, EAddChildFlags.AUTO_TRANSFORM);
		state.m_bLight = true;
		s_iLights++;
	}

	//------------------------------------------------------------------------------------------------
	//! The sound engine gives up a loop that nobody hears, so a siren that comes nearer has to be started again
	protected void CheckSiren()
	{
		if (m_eSignal != TCF_ESpecialSignal.LIGHTS_AND_SIREN || !m_SoundComponent)
			return;

		if (m_Siren != AudioHandle.Invalid && !m_SoundComponent.IsFinishedPlaying(m_Siren))
			return;

		m_Siren = m_SoundComponent.SoundEvent(m_sSirenEvent);
	}

	//------------------------------------------------------------------------------------------------
	protected void StopSiren()
	{
		if (m_Siren == AudioHandle.Invalid)
			return;

		// Allowed to fade, a loop would play on to the end of its sample
		AudioSystem.TerminateSoundFadeOut(m_Siren, false, 0);
		m_Siren = AudioHandle.Invalid;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsDriverSlot(BaseCompartmentManagerComponent manager, int managerId, int slotID)
	{
		return manager && PilotCompartmentSlot.Cast(manager.FindCompartment(slotID, managerId));
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: nobody at the wheel, no siren. The lights may stay on.
	protected void OnCompartmentLeft(IEntity vehicle, BaseCompartmentManagerComponent manager, IEntity occupant, int managerId, int slotID)
	{
		if (m_eSignal == TCF_ESpecialSignal.LIGHTS_AND_SIREN && IsDriverSlot(manager, managerId, slotID))
			SetSignal(TCF_ESpecialSignal.LIGHTS);
	}

	//------------------------------------------------------------------------------------------------
	//! Authority: the body of a player who lost the connection can stay at the wheel and wait for them, so nobody leaves the seat
	protected void OnPlayerDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		if (m_eSignal != TCF_ESpecialSignal.LIGHTS_AND_SIREN)
			return;

		IEntity driver = GetGame().GetPlayerManager().GetPlayerControlledEntity(playerId);
		if (!driver)
			return;

		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(driver.FindComponent(CompartmentAccessComponent));
		if (!access)
			return;

		PilotCompartmentSlot seat = PilotCompartmentSlot.Cast(access.GetCompartment());
		if (seat && seat.GetVehicle() == GetOwner())
			SetSignal(TCF_ESpecialSignal.LIGHTS);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnPowerChanged(bool hasPower)
	{
		if (!hasPower)
			SetSignal(TCF_ESpecialSignal.OFF);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnDamageStateChanged(EDamageState state)
	{
		if (state == EDamageState.DESTROYED)
			SetSignal(TCF_ESpecialSignal.OFF);
	}

	//------------------------------------------------------------------------------------------------
	protected override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode())
			return;

		SetEventMask(owner, EntityEvent.INIT);
	}

	//------------------------------------------------------------------------------------------------
	protected override void EOnInit(IEntity owner)
	{
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_SoundComponent = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		m_PowerComponent = SCR_PowerComponent.Cast(owner.FindComponent(SCR_PowerComponent));
		if (m_RplComponent && m_RplComponent.IsProxy())
			return;

		EventHandlerManagerComponent events = EventHandlerManagerComponent.Cast(owner.FindComponent(EventHandlerManagerComponent));
		if (events)
			events.RegisterScriptHandler("OnCompartmentLeft", this, OnCompartmentLeft, true, false);

		if (m_PowerComponent)
			m_PowerComponent.GetEventBatteryStateChanged().Insert(OnPowerChanged);

		// The vehicle itself does not know its damage manager yet at this moment
		SCR_DamageManagerComponent damageManager = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (damageManager)
			damageManager.GetOnDamageStateChanged().Insert(OnDamageStateChanged);

		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnPlayerDisconnected().Insert(OnPlayerDisconnected);
	}

	//------------------------------------------------------------------------------------------------
	protected override void OnDelete(IEntity owner)
	{
		SCR_BaseGameMode gameMode = SCR_BaseGameMode.Cast(GetGame().GetGameMode());
		if (gameMode)
			gameMode.GetOnPlayerDisconnected().Remove(OnPlayerDisconnected);

		StopSiren();
		StopLamps();
		super.OnDelete(owner);
	}
}
