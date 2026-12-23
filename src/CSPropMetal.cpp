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

#include "tinyxml.h"

#include "CSPropMetal.h"

CSPropMetal::CSPropMetal(ParameterSet* paraSet) : CSProperties(paraSet) {Type=METAL;}
CSPropMetal::CSPropMetal(CSPropMetal* prop, bool copyPrim) : CSProperties(prop, copyPrim)
{
	Type=METAL;
	m_Seamless = prop->m_Seamless;
}
CSPropMetal::CSPropMetal(unsigned int ID, ParameterSet* paraSet) : CSProperties(ID,paraSet) {Type=METAL;}
CSPropMetal::~CSPropMetal() {}

bool CSPropMetal::Write2XML(TiXmlNode& root, bool parameterised, bool sparse)
{
	if (CSProperties::Write2XML(root,parameterised,sparse) == false) return false;
	TiXmlElement* prop=root.ToElement();
	if (prop==NULL) return false;

	if (IsSeamlessSet())
		prop->SetAttribute("Seamless",m_Seamless);

	return true;
}

bool CSPropMetal::ReadFromXML(TiXmlNode &root)
{
	if (CSProperties::ReadFromXML(root)==false) return false;
	TiXmlElement* prop=root.ToElement();
	if (prop==NULL) return false;

	UnsetSeamless();
	int val=0;
	int EC = prop->QueryIntAttribute("Seamless",&val);
	if ((EC==TIXML_SUCCESS) && ((val==0) || (val==1)))
		SetSeamless(val==1);
	else if (EC!=TIXML_NO_ATTRIBUTE)
		std::cerr << "CSPropMetal::ReadFromXML: Warning: Seamless of \"" << GetName() << "\" must be 0 or 1. Ignored." << std::endl;

	return true;
}

void CSPropMetal::ShowPropertyStatus(std::ostream& stream)
{
	CSProperties::ShowPropertyStatus(stream);
	stream << "  Seamless: " << (IsSeamlessSet() ? (GetSeamless() ? "yes" : "no") : "not set") << std::endl;
}
