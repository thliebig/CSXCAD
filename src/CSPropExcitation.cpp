/*
*	Copyright (C) 2008-2025 Thorsten Liebig (Thorsten.Liebig@gmx.de)
*	Copyright (C) 2023-2025 Gadi Lahav (gadi@rfwithcare.com)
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

#include "CSPropExcitation.h"

CSPropExcitation::CSPropExcitation(ParameterSet* paraSet,unsigned int number) : CSProperties(paraSet) {Type=EXCITATION;Init();uiNumber=number;}
CSPropExcitation::CSPropExcitation(CSPropExcitation* prop, bool copyPrim) : CSProperties(prop, copyPrim)
{
	Type=EXCITATION;
	Init();
	uiNumber=prop->uiNumber;
	iExcitType=prop->iExcitType;
	m_enabled=prop->m_enabled;
	coordInputType=prop->coordInputType;
	m_Frequency.Copy(&prop->m_Frequency);
	Delay.Copy(&prop->Delay);

	m_WeightFile     = prop->m_WeightFile;
	m_WeightFileData = prop->m_WeightFileData;
	for (int n=0; n<3; ++n) m_WeightOrigin[n] = prop->m_WeightOrigin[n];

	for (unsigned int i=0;i<3;++i)
	{
		ActiveDir[i]=prop->ActiveDir[i];
		Excitation[i].Copy(&prop->Excitation[i]);
		WeightFct[i].Copy(&prop->WeightFct[i]);
		PropagationDir[i].Copy(&prop->PropagationDir[i]);
	}
}
CSPropExcitation::CSPropExcitation(unsigned int ID, ParameterSet* paraSet) : CSProperties(ID,paraSet) {Type=EXCITATION;Init();}
CSPropExcitation::~CSPropExcitation() {}

void CSPropExcitation::SetNumber(unsigned int val) {uiNumber=val;}
unsigned int CSPropExcitation::GetNumber() {return uiNumber;}

void CSPropExcitation::SetExcitType(int val) {iExcitType=val;}
int CSPropExcitation::GetExcitType() {return iExcitType;}

void CSPropExcitation::SetExcitation(double val, int Component)
{
	if ((Component<0) || (Component>=3)) return;
	Excitation[Component].SetValue(val);
}

void CSPropExcitation::SetExcitation(const std::string val, int Component)
{
	if ((Component<0) || (Component>=3)) return;
	Excitation[Component].SetValue(val);
}

double CSPropExcitation::GetExcitation(int Component)
{
	if ((Component<0) || (Component>=3)) return 0;
	return Excitation[Component].GetValue();
}

const std::string CSPropExcitation::GetExcitationString(int Comp)
{
	if ((Comp<0) || (Comp>=3)) return std::string();
	return Excitation[Comp].GetString();
}

void CSPropExcitation::SetActiveDir(bool active, int Component)
{
	if ((Component<0) || (Component>=3)) return;
	ActiveDir[Component]=active;
}

bool CSPropExcitation::GetActiveDir(int Component)
{
	if ((Component<0) || (Component>=3)) return false;
	return ActiveDir[Component];
}

int CSPropExcitation::SetWeightFunction(const std::string fct, int ny)
{
	if ((ny>=0) && (ny<3))
	{
		m_WeightFile.clear();
		m_WeightFileData.Clear();
		if (fct.empty())
		{
			WeightFct[ny].SetValue(0.0);
			return 0;
		}
		return WeightFct[ny].SetValue(fct);
	}
	return 0;
}

const std::string CSPropExcitation::GetWeightFunction(int ny) {if ((ny>=0) && (ny<3)) {return WeightFct[ny].GetString();} else return std::string();}

void CSPropExcitation::SetWeightFile(std::string fileName)
{
	m_WeightFile = fileName;
	m_WeightFileData.Clear();
}

std::string CSPropExcitation::GetWeightFile()
{
	return m_WeightFile;
}

double CSPropExcitation::GetWeightedExcitation(int ny, const double* coords)
{
	if ((ny<0) || (ny>=3)) return 0;
	//Warning: this is not reentrant....!!!!
	// Convert input to Cartesian, then apply weight origin shift
	double loc_coords[3] = {coords[0],coords[1],coords[2]};
	if (coordInputType==1)
	{
		loc_coords[0] = coords[0]*cos(coords[1]);
		loc_coords[1] = coords[0]*sin(coords[1]);
	}
	loc_coords[0] -= m_WeightOrigin[0];
	loc_coords[1] -= m_WeightOrigin[1];
	loc_coords[2] -= m_WeightOrigin[2];

	double rho   = sqrt(loc_coords[0]*loc_coords[0] + loc_coords[1]*loc_coords[1]);
	double alpha = atan2(loc_coords[1], loc_coords[0]);
	double r     = sqrt(loc_coords[0]*loc_coords[0] + loc_coords[1]*loc_coords[1] + loc_coords[2]*loc_coords[2]);
	double theta = asin(1) - atan(loc_coords[2] / rho);

	double cWeight;
	if (!m_WeightFile.empty())
	{
		if (!m_WeightFileData.IsLoaded())
			m_WeightFileData.ReadFromHDF5(m_WeightFile);

		if (!m_WeightFileData.IsLoaded())
		{
			std::cerr << "CSPropExcitation::GetWeightedExcitation: weight file '" << m_WeightFile << "' could not be loaded\n";
			return 0.0;
		}

		int nPy = 0, checkSum = 0;
		for (int dirIdx = 0; dirIdx < 3; dirIdx++)
		{
			nPy      += (PropagationDir[dirIdx].GetValue() != 0) * (dirIdx + 1);
			checkSum += (PropagationDir[dirIdx].GetValue() != 0);
		}
		nPy--;

		if ((nPy < 0) || (checkSum != 1))
		{
			std::cerr << "CSPropExcitation::GetWeightedExcitation: cannot determine propagation direction, "
			             "PropagationDir = ("
			          << PropagationDir[0].GetValue() << ", "
			          << PropagationDir[1].GetValue() << ", "
			          << PropagationDir[2].GetValue() << ")\n";
			return 0.0;
		}

		const int nPyp  = (nPy + 1) % 3;
		const int nPypp = (nPy + 2) % 3;

		cWeight = 0.0;
		if (nPy != ny)
		{
			// fields[0]=Ex (first transverse), fields[1]=Ey (second transverse)
			auto fields = m_WeightFileData.LinInterp2(loc_coords[nPyp], loc_coords[nPypp]);
			cWeight = fields[int(ny == nPypp)];
		}
	}
	else
	{
		coordPara[0]->SetValue(loc_coords[0]);
		coordPara[1]->SetValue(loc_coords[1]);
		coordPara[2]->SetValue(loc_coords[2]);
		coordPara[3]->SetValue(rho); //rho
		coordPara[4]->SetValue(r); //r
		coordPara[5]->SetValue(alpha);
		coordPara[6]->SetValue(theta); //theta

		int EC = WeightFct[ny].Evaluate();
		if (EC)
			std::cerr << "CSPropExcitation::GetWeightedExcitation: error evaluating weight function "
			             "(ID: " << this->GetID() << ", n=" << ny << "): " << PSErrorCode2Msg(EC) << "\n";
		cWeight = WeightFct[ny].GetValue();
	}
	return cWeight * GetExcitation(ny);
}

void CSPropExcitation::SetDelay(double val)	{Delay.SetValue(val);}

void CSPropExcitation::SetDelay(const std::string val) {Delay.SetValue(val);}

double CSPropExcitation::GetDelay(){return Delay.GetValue();}

const std::string CSPropExcitation::GetDelayString(){return Delay.GetString();}

void CSPropExcitation::Init()
{
	uiNumber=0;
	iExcitType=1;
	m_enabled=true;
	coordInputType=UNDEFINED_CS;
	m_Frequency.SetValue(0.0);
	Delay.SetValue(0.0);
	Delay.SetParameterSet(clParaSet);
	for (unsigned int i=0;i<3;++i)
	{
		ActiveDir[i]=true;
		Excitation[i].SetValue(0.0);
		Excitation[i].SetParameterSet(clParaSet);
		WeightFct[i].SetValue(1.0);
		WeightFct[i].SetParameterSet(coordParaSet);
	}

	m_WeightFile.clear();
	m_WeightFileData.Clear();
	m_WeightOrigin[0] = m_WeightOrigin[1] = m_WeightOrigin[2] = 0.0;
}

void CSPropExcitation::SetPropagationDir(double val, int Component)
{
	if ((Component<0) || (Component>=3)) return;
	PropagationDir[Component].SetValue(val);
}

void CSPropExcitation::SetPropagationDir(const std::string val, int Component)
{
	if ((Component<0) || (Component>=3)) return;
	PropagationDir[Component].SetValue(val);
}

double CSPropExcitation::GetPropagationDir(int Component)
{
	if ((Component<0) || (Component>=3)) return 0;
	return PropagationDir[Component].GetValue();
}

const std::string CSPropExcitation::GetPropagationDirString(int Comp)
{
	if ((Comp<0) || (Comp>=3)) return std::string();
	return PropagationDir[Comp].GetString();
}

bool CSPropExcitation::Update(std::string *ErrStr)
{
	bool bOK=true;
	int EC=0;
	for (unsigned int i=0;i<3;++i)
	{
		EC=Excitation[i].Evaluate();
		if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
		if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
		{
			std::stringstream stream;
			stream << std::endl << "Error in Excitation-Property Excitaion-Value (ID: " << uiID << "): ";
			ErrStr->append(stream.str());
			PSErrorCode2Msg(EC,ErrStr);
		}
		EC=PropagationDir[i].Evaluate();
		if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
		if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
		{
			std::stringstream stream;
			stream << std::endl << "Error in Excitation-Property PropagationDir-Value (ID: " << uiID << "): ";
			ErrStr->append(stream.str());
			PSErrorCode2Msg(EC,ErrStr);
		}
	}
	EC=m_Frequency.Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		std::stringstream stream;
		stream << std::endl << "Error in Excitation-Property Frequency-Value";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}
	EC=Delay.Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		std::stringstream stream;
		stream << std::endl << "Error in Excitation-Property Delay-Value";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}
	return bOK;
}

bool CSPropExcitation::Write2XML(TiXmlNode& root, bool parameterised, bool sparse)
{
	if (CSProperties::Write2XML(root,parameterised,sparse) == false) return false;
	TiXmlElement* prop=root.ToElement();
	if (prop==NULL) return false;

	prop->SetAttribute("Number",(int)uiNumber);
	prop->SetAttribute("Enabled",m_enabled);
	WriteTerm(m_Frequency,*prop,"Frequency",parameterised);
	WriteTerm(Delay,*prop,"Delay",parameterised);

	prop->SetAttribute("Type",iExcitType);
	WriteVectorTerm(Excitation,*prop,"Excite",parameterised);


	if (!m_WeightFile.empty())
		prop->SetAttribute("WeightFile", m_WeightFile.c_str());
	if (m_WeightOrigin[0]!=0.0 || m_WeightOrigin[1]!=0.0 || m_WeightOrigin[2]!=0.0)
	{
		TiXmlElement WO("WeightOrigin");
		WO.SetAttribute("X", Double2String(m_WeightOrigin[0]).c_str());
		WO.SetAttribute("Y", Double2String(m_WeightOrigin[1]).c_str());
		WO.SetAttribute("Z", Double2String(m_WeightOrigin[2]).c_str());
		prop->InsertEndChild(WO);
	}

	TiXmlElement Weight("Weight");
	WriteTerm(WeightFct[0],Weight,"X",parameterised);
	WriteTerm(WeightFct[1],Weight,"Y",parameterised);
	WriteTerm(WeightFct[2],Weight,"Z",parameterised);
	prop->InsertEndChild(Weight);

	WriteVectorTerm(PropagationDir,*prop,"PropDir",parameterised);

	return true;
}

bool CSPropExcitation::ReadFromXML(TiXmlNode &root)
{
	if (CSProperties::ReadFromXML(root)==false) return false;

	TiXmlElement *prop = root.ToElement();
	if (prop==NULL) return false;

	int iHelp;
	if (prop->QueryIntAttribute("Number",&iHelp)!=TIXML_SUCCESS) uiNumber=0;
	else uiNumber=(unsigned int)iHelp;

	prop->QueryBoolAttribute("Enabled",&m_enabled);

	m_WeightFile.clear();
	if (prop->QueryIntAttribute("Type",&iExcitType)!=TIXML_SUCCESS) return false;

	if (ReadVectorTerm(Excitation,*prop,"Excite",0.0)==false) return false;

	ReadTerm(m_Frequency,*prop,"Frequency");
	ReadTerm(Delay,*prop,"Delay");

	if (prop->QueryStringAttribute("WeightFile", &m_WeightFile) != TIXML_SUCCESS)
		m_WeightFile.clear();

	m_WeightOrigin[0] = m_WeightOrigin[1] = m_WeightOrigin[2] = 0.0;
	TiXmlElement* wo = prop->FirstChildElement("WeightOrigin");
	if (wo)
	{
		wo->QueryDoubleAttribute("X", &m_WeightOrigin[0]);
		wo->QueryDoubleAttribute("Y", &m_WeightOrigin[1]);
		wo->QueryDoubleAttribute("Z", &m_WeightOrigin[2]);
	}

	if (m_WeightFile.empty())
	{
		TiXmlElement *weight = prop->FirstChildElement("Weight");
		if (weight!=NULL)
		{
			ReadTerm(WeightFct[0],*weight,"X");
			ReadTerm(WeightFct[1],*weight,"Y");
			ReadTerm(WeightFct[2],*weight,"Z");
		}
	}

	ReadVectorTerm(PropagationDir,*prop,"PropDir",0.0);

	return true;
}

void CSPropExcitation::ShowPropertyStatus(std::ostream& stream)
{
	CSProperties::ShowPropertyStatus(stream);
	stream << " --- Excitation Properties --- " << std::endl;
	stream << "  Type: " << iExcitType << std::endl;
	stream << "  Enabled: " << m_enabled << std::endl;
	stream << "  Active directions: " << ActiveDir[0] << "," << ActiveDir[1] << "," << ActiveDir[2] << std::endl;
	stream << "  Excitation\t: " << Excitation[0].GetValueString() << ", "  << Excitation[1].GetValueString() << ", "  << Excitation[2].GetValueString()  << std::endl;
	stream << "  Weighting\t: " << WeightFct[0].GetValueString() << ", "  << WeightFct[1].GetValueString() << ", "  << WeightFct[2].GetValueString()  << std::endl;
	stream << "  Propagation Dir: " << PropagationDir[0].GetValueString() << ", "  << PropagationDir[1].GetValueString() << ", "  << PropagationDir[2].GetValueString()  << std::endl;
	stream << "  Delay\t\t: " << Delay.GetValueString() << std::endl;
}
