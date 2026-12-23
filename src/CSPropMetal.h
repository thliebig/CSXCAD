/*
*	Copyright (C) 2008-2025 Thorsten Liebig (Thorsten.Liebig@gmx.de)
*
*	This program is free software: you can redistribute it and/or modify
*	it under the terms of the GNU Lesser General Public License as published
*	by the Free Software Foundation, either version 3 of the License, or
*	(at your option) any later version.
*
*	This program is distributed in the hope that it will be useful,
*	but WITHOUT ANY WARRANTY; without even the implied warranty of
*	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*	GNU Lesser General Public License for more details.
*
*	You should have received a copy of the GNU Lesser General Public License
*	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include "CSProperties.h"

//! Continuous Structure Metal Property
/*!
  This Property defines a metal property (aka. PEC).

  Seamless asks for a surface without gaps when the conductor is meshed: what is connected stays connected. A
  sheet stays open at its rim, a solid is closed. If it is not set, this is up to the solver.
  */
class CSXCAD_EXPORT CSPropMetal : public CSProperties
{
public:
	CSPropMetal(ParameterSet* paraSet);
	CSPropMetal(CSPropMetal* prop, bool copyPrim=false);
	CSPropMetal(unsigned int ID, ParameterSet* paraSet);
	virtual ~CSPropMetal();

	virtual bool GetMaterial() const {return true;}

	//! Create a copy of this property. Optional: Copy all primitives assigned to this property too.
	virtual CSProperties* GetCopy(bool incl_prim=false) {return new CSPropMetal(this, incl_prim);}

	//! Get PropertyType as a xml element name \sa PropertyType and GetType
	virtual const std::string GetTypeXMLString() const {return std::string("Metal");}

	virtual bool Write2XML(TiXmlNode& root, bool parameterised=true, bool sparse=false);
	virtual bool ReadFromXML(TiXmlNode &root);

	//! Set whether the surface must have no gaps when it is meshed
	void SetSeamless(bool val) {m_Seamless = val ? 1 : 0;}
	//! Leave it to the solver whether the surface may have gaps (default)
	void UnsetSeamless() {m_Seamless = -1;}
	//! Check whether seamless is set, on or off
	bool IsSeamlessSet() const {return m_Seamless>=0;}
	//! Get whether the surface must have no gaps when it is meshed, or the given default of the solver if this is not set
	bool GetSeamless(bool solverDefault=false) const {return IsSeamlessSet() ? (m_Seamless==1) : solverDefault;}

	virtual void ShowPropertyStatus(std::ostream& stream);

protected:
	int m_Seamless = -1; // 0: off, 1: on, -1: not set
};
