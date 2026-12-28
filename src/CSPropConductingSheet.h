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

#include "CSPropMetal.h"

//! Continuous Structure Conducting Sheet Property: a conductor with finite conductivity
/*!
  A conductor with finite conductivity, e.g. copper. Its primitives give its shape; a 2D primitive (a sheet)
  has no thickness of its own and takes Thickness. A solver may use it for bodies thinner than the mesh, too.
  The optional Roughness is the rms height of the surface profile (Rq); 0 is a smooth surface. How a solver
  models the conductor and its roughness is up to the solver.
  A material with Kappa (CSPropMaterial) describes a conductor with finite conductivity too, as a lossy medium.
  */
class CSXCAD_EXPORT CSPropConductingSheet : public CSPropMetal
{
public:
	CSPropConductingSheet(ParameterSet* paraSet);
	CSPropConductingSheet(CSPropConductingSheet* prop, bool copyPrim=false);
	CSPropConductingSheet(unsigned int ID, ParameterSet* paraSet);
	virtual ~CSPropConductingSheet();

	//! Create a copy of this property. Optional: Copy all primitives assigned to this property too.
	virtual CSProperties* GetCopy(bool incl_prim=false) {return new CSPropConductingSheet(this, incl_prim);}

	virtual void Init();

	//! Get PropertyType as a xml element name \sa PropertyType and GetType
	virtual const std::string GetTypeXMLString() const {return std::string("ConductingSheet");}

	//! Set the Conductivity
	void SetConductivity(double val) {Conductivity.SetValue(val);}
	//! Set the Conductivity
	int  SetConductivity(const std::string val)  {return Conductivity.SetValue(val);}
	//! Get the Conductivity
	double GetConductivity() {return Conductivity.GetValue();}
	//! Get the Conductivity as a string
	const std::string GetConductivityTerm() {return Conductivity.GetString();}

	//! Set the Thickness of 2D primitives, which have none of their own; a solver may use it for thin bodies, too
	void SetThickness(double val) {Thickness.SetValue(val);}
	//! Set the Thickness of 2D primitives, which have none of their own; a solver may use it for thin bodies, too
	int  SetThickness(const std::string val)  {return Thickness.SetValue(val);}
	//! Get the Thickness
	double GetThickness() {return Thickness.GetValue();}
	//! Get the Thickness as a string
	const std::string GetThicknessTerm() {return Thickness.GetString();}

	//! Set the surface roughness, the rms height of the surface profile (Rq); 0 is a smooth surface
	void SetRoughness(double val) {Roughness.SetValue(val);}
	//! Set the surface roughness, the rms height of the surface profile (Rq); 0 is a smooth surface
	int  SetRoughness(const std::string val)  {return Roughness.SetValue(val);}
	//! Get the surface roughness, the rms height of the surface profile (Rq)
	double GetRoughness() {return Roughness.GetValue();}
	//! Get the surface roughness as a string
	const std::string GetRoughnessTerm() {return Roughness.GetString();}

	virtual bool Update(std::string *ErrStr=NULL);

	virtual bool Write2XML(TiXmlNode& root, bool parameterised=true, bool sparse=false);
	virtual bool ReadFromXML(TiXmlNode &root);

	virtual void ShowPropertyStatus(std::ostream& stream);

protected:
	ParameterScalar Conductivity;
	ParameterScalar Thickness;
	ParameterScalar Roughness;
};
