/*
*	Copyright (C) 2008-2012 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
#include <hdf5.h>
#include <hdf5_hl.h>

#include <algorithm>
#include <climits>
#include <cstdint>

#include "ParameterCoord.h"
#include "CSPropDiscMaterial.h"
#include "HDF5Utils.h"

namespace {
void* ReadDataSet(std::string filename, std::string d_name, hid_t type_id, int &rank, size_t &size, bool debug=false)
{
	herr_t status;
	H5T_class_t class_id;
	size_t type_size;
	rank = -1;

	hid_t file_id = H5Fopen( filename.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT );
	if (file_id < 0)
	{
		if (debug)
			std::cerr << __func__ << ": Failed to open file, skipping..." << std::endl;
		H5Fclose(file_id);
		return NULL;
	}

	if (H5Lexists(file_id, d_name.c_str(), H5P_DEFAULT)<=0)
	{
		if (debug)
			std::cerr << __func__ << ": Warning, dataset: \"" << d_name << "\" not found... skipping" << std::endl;
		H5Fclose(file_id);
		return NULL;
	}

	status = H5LTget_dataset_ndims(file_id, d_name.c_str(), &rank);
	if (status < 0)
	{
		if (debug)
			std::cerr << __func__ << ": Warning, failed to read dimension for dataset: \"" << d_name << "\" skipping..." << std::endl;
		H5Fclose(file_id);
		return NULL;
	}

	hsize_t* dims = new hsize_t[rank];
	status = H5LTget_dataset_info( file_id, d_name.c_str(), dims, &class_id, &type_size);
	if (status < 0)
	{
		if (debug)
			std::cerr << __func__ << ": Warning, failed to read dataset info: \"" << d_name << "\" skipping..." << std::endl;
		delete[] dims;
		H5Fclose(file_id);
		return NULL;
	}

	hsize_t count = 1;
	for (int n=0;n<rank;++n)
	{
		if ((dims[n]>0) && (count > SIZE_MAX/dims[n]))
		{
			std::cerr << __func__ << ": Error, dataset \"" << d_name << "\" is too large" << std::endl;
			delete[] dims;
			H5Fclose(file_id);
			return NULL;
		}
		count*=dims[n];
	}
	size = static_cast<size_t>(count);
	delete[] dims; dims = NULL;

	void* data;
	if (type_id==H5T_NATIVE_FLOAT)
		data = (void*) new float[size];
	else if (type_id==H5T_NATIVE_INT)
		data = (void*) new int[size];
	else if (type_id==H5T_NATIVE_UINT8)
		data = (void*) new uint8[size];
	else
	{
		std::cerr << __func__ << ": Error, unknown data type" << std::endl;
		H5Fclose(file_id);
		return NULL;
	}

	status = H5LTread_dataset( file_id, d_name.c_str(), type_id, data );
	if (status < 0)
	{
		if (debug)
			std::cerr << __func__ << ": Warning, failed to read dataset: \"" << d_name << "\" skipping..." << std::endl;
		if (type_id==H5T_NATIVE_FLOAT)
			delete[] (float*)data;
		else if (type_id==H5T_NATIVE_INT)
			delete[] (int*)data;
		else if (type_id==H5T_NATIVE_UINT8)
			delete[] (uint8*)data;
		H5Fclose(file_id);
		return NULL;
	}

	H5Fclose(file_id);
	return data;
}

// index of voxel pos in the voxel data of a mesh with mesh_size lines
size_t VoxelIndex(const unsigned int pos[3], const unsigned int mesh_size[3])
{
	return pos[0] + size_t(mesh_size[0]-1) * (pos[1] + size_t(mesh_size[1]-1)*pos[2]);
}
} // namespace

CSPropDiscMaterial::CSPropDiscMaterial(ParameterSet* paraSet) : CSPropMaterial(paraSet)
{
	Type=(CSProperties::PropertyType)(DISCRETE_MATERIAL | MATERIAL);
	Init();
}

CSPropDiscMaterial::CSPropDiscMaterial(CSPropDiscMaterial* prop, bool copyPrim) : CSPropMaterial(prop, copyPrim)
{
	Type=(CSProperties::PropertyType)(DISCRETE_MATERIAL | MATERIAL);
	Init();
	m_Filename = prop->m_Filename;
	m_FileType = prop->m_FileType;
	m_DB_Background = prop->m_DB_Background;
	m_Scale = prop->m_Scale;
	if (prop->m_Transform)
	{
		m_Transform = CSTransform::New(prop->m_Transform);
		if (m_Transform) m_Transform->SetOwner(this);
	}
	//Copy does not read the data!!
}

CSPropDiscMaterial::CSPropDiscMaterial(unsigned int ID, ParameterSet* paraSet) : CSPropMaterial(ID, paraSet)
{
	Type=(CSProperties::PropertyType)(DISCRETE_MATERIAL | MATERIAL);
	Init();
}

CSPropDiscMaterial::~CSPropDiscMaterial()
{
	for (int n=0;n<3;++n)
	{
		delete[] m_mesh[n];
		m_mesh[n]=NULL;
	}
	delete[] m_Disc_Ind;
	m_Disc_Ind=NULL;
	delete[] m_Disc_epsR;
	m_Disc_epsR=NULL;
	delete[] m_Disc_kappa;
	m_Disc_kappa=NULL;
	delete[] m_Disc_mueR;
	m_Disc_mueR=NULL;
	delete[] m_Disc_sigma;
	m_Disc_sigma=NULL;
	delete[] m_Disc_Density;
	m_Disc_Density=NULL;

	delete m_Transform;
	m_Transform=NULL;
}

size_t CSPropDiscMaterial::GetWeightingPos(const double* inCoords)
{
	double coords[3];
	TransformCoordSystem(inCoords, coords, coordInputType, CARTESIAN);
	if (m_Transform)
		m_Transform->InvertTransform(coords,coords);
	for (int n=0;n<3;++n)
		coords[n]/=m_Scale;
	unsigned int pos[3];
	if (!(m_mesh[0] && m_mesh[1] && m_mesh[2]))
		return -1;
	for (int n=0;n<3;++n)
	{
		if (coords[n]<m_mesh[n][0])
			return -1;
		if (coords[n]>m_mesh[n][m_Size[n]-1])
			return -1;
		pos[n]=0;
		for (unsigned int i=1;i<m_Size[n];++i)
		{
			if (coords[n]<m_mesh[n][i])
			{
				pos[n]=i-1;
				break;
			}
		}
	}
	return VoxelIndex(pos, m_Size);
}

int CSPropDiscMaterial::GetDBPos(const double* coords)
{
	if (m_Disc_Ind==NULL)
		return -1;
	size_t pos = GetWeightingPos(coords);
	if (pos==(size_t)-1)
		return -1;
	// material with index 0 is assumed to be background material
	if ((m_DB_Background==false) && (m_Disc_Ind[pos]==0))
			return -1;
	int db_pos = (int)m_Disc_Ind[pos];
	if (db_pos>=(int)m_DB_size)
	{
		//sanity check, this should not happen!!!
		std::cerr << __func__ << ": Error, false DB position!" << std::endl;
		return -1;
	}
	return db_pos;
}

double CSPropDiscMaterial::GetEpsilonWeighted(int ny, const double* inCoords)
{
	EnsureFileLoaded();
	if (m_Disc_epsR==NULL)
		return CSPropMaterial::GetEpsilonWeighted(ny,inCoords);
	int pos = GetDBPos(inCoords);
	if (pos<0)
		return CSPropMaterial::GetEpsilonWeighted(ny,inCoords);
	return m_Disc_epsR[pos];
}

double CSPropDiscMaterial::GetKappaWeighted(int ny, const double* inCoords)
{
	EnsureFileLoaded();
	if (m_Disc_kappa==NULL)
		return CSPropMaterial::GetKappaWeighted(ny,inCoords);
	int pos = GetDBPos(inCoords);
	if (pos<0)
		return CSPropMaterial::GetKappaWeighted(ny,inCoords);
	return m_Disc_kappa[pos];
}

double CSPropDiscMaterial::GetMueWeighted(int ny, const double* inCoords)
{
	EnsureFileLoaded();
	if (m_Disc_mueR==NULL)
		return CSPropMaterial::GetMueWeighted(ny,inCoords);
	int pos = GetDBPos(inCoords);
	if (pos<0)
		return CSPropMaterial::GetMueWeighted(ny,inCoords);
	return m_Disc_mueR[pos];
}

double CSPropDiscMaterial::GetSigmaWeighted(int ny, const double* inCoords)
{
	EnsureFileLoaded();
	if (m_Disc_sigma==NULL)
		return CSPropMaterial::GetSigmaWeighted(ny,inCoords);
	int pos = GetDBPos(inCoords);
	if (pos<0)
		return CSPropMaterial::GetSigmaWeighted(ny,inCoords);
	return m_Disc_sigma[pos];
}

double CSPropDiscMaterial::GetDensityWeighted(const double* inCoords)
{
	EnsureFileLoaded();
	if (m_Disc_Density==NULL)
		return CSPropMaterial::GetDensityWeighted(inCoords);
	int pos = GetDBPos(inCoords);
	if (pos<0)
		return CSPropMaterial::GetDensityWeighted(inCoords);
	return m_Disc_Density[pos];
}

void CSPropDiscMaterial::Init()
{
	m_Filename.clear();
	m_FileType=-1;

	m_DB_size = 0;
	m_DB_Background = true;

	for (int n=0;n<3;++n)
	{
		m_mesh[n]=NULL;
		m_Size[n]=0;
	}
	m_Disc_Ind=NULL;
	m_Disc_epsR=NULL;
	m_Disc_kappa=NULL;
	m_Disc_mueR=NULL;
	m_Disc_sigma=NULL;
	m_Disc_Density=NULL;

	m_Scale=1;
	m_FileRead=false;
	m_Transform=NULL;

	CSPropMaterial::Init();
}

CSTransform* CSPropDiscMaterial::GetTransform()
{
	if (m_Transform==NULL)
		m_Transform = new CSTransform(clParaSet);
	m_Transform->SetOwner(this);
	return m_Transform;
}

void CSPropDiscMaterial::SetTransform(CSTransform* transform)
{
	if (transform == m_Transform)
		return;
	delete m_Transform;
	m_Transform = transform;
	if (m_Transform) m_Transform->SetOwner(this);
}

bool CSPropDiscMaterial::Write2XML(TiXmlNode& root, bool parameterised, bool sparse)
{
	if (CSPropMaterial::Write2XML(root,parameterised,sparse) == false) return false;
	TiXmlElement* prop=root.ToElement();
	if (prop==NULL) return false;

	TiXmlElement filename("DiscFile");
	filename.SetAttribute("Type",m_FileType);
	filename.SetAttribute("File",m_Filename.c_str());
	filename.SetAttribute("UseDBBackground",(int)m_DB_Background);
	filename.SetAttribute("Scale", Double2String(m_Scale).c_str());

	if (m_Transform)
		m_Transform->Write2XML(prop);

	prop->InsertEndChild(filename);

	return true;
}

bool CSPropDiscMaterial::ReadFromXML(TiXmlNode &root)
{
	if (CSPropMaterial::ReadFromXML(root)==false) return false;
	TiXmlElement* prop=root.ToElement();

	if (prop==NULL) return false;

	delete m_Transform;
	m_Transform = CSTransform::New(prop, clParaSet);

	TiXmlElement* dfElem = prop->FirstChildElement("DiscFile");
	if (dfElem)
	{
		// Canonical format: File/Scale inside <DiscFile> child element (matches Write2XML).
		m_FileType = 0;
		dfElem->QueryIntAttribute("Type",&m_FileType);
		if (dfElem->QueryStringAttribute("File",&m_Filename)!=TIXML_SUCCESS)
			m_Filename.clear();

		int help;
		if (dfElem->QueryIntAttribute("UseDBBackground",&help)==TIXML_SUCCESS)
			SetUseDataBaseForBackground(help!=0);

		if (dfElem->QueryDoubleAttribute("Scale",&m_Scale)!=TIXML_SUCCESS)
			m_Scale=1;
	}
	else
	{
		// Legacy format: File/Scale as attributes on <DiscMaterial> element.
		// Read for backward compatibility with older serializers.
		m_FileType = 0;
		prop->QueryIntAttribute("Type",&m_FileType);
		if (prop->QueryStringAttribute("File",&m_Filename)!=TIXML_SUCCESS)
			m_Filename.clear();

		int help;
		if (prop->QueryIntAttribute("UseDBBackground",&help)==TIXML_SUCCESS)
			SetUseDataBaseForBackground(help!=0);

		if (prop->QueryDoubleAttribute("Scale",&m_Scale)!=TIXML_SUCCESS)
			m_Scale=1;
	}

	return true;
}

void CSPropDiscMaterial::EnsureFileLoaded()
{
	// called concurrently by the multi-threaded operator setup: only one thread
	// may read the file, the others have to wait until the data is complete
	if (m_FileRead)
		return;
	std::lock_guard<std::mutex> lock(m_FileMutex);
	if (!m_FileRead)
		ReadFile();
}

bool CSPropDiscMaterial::ReadFile()
{
	bool ok = false;
	if (m_Filename.empty())
		ok = false;
	else if (m_FileType==0)
		ok = ReadHDF5(m_Filename);
	else
		std::cerr << "CSPropDiscMaterial::ReadFile: Unknown file type or no filename given." << std::endl;
	m_FileRead = true;
	return ok;
}

bool CSPropDiscMaterial::ReadHDF5( std::string filename )
{
	m_Filename = filename;
	std::cout << __func__ << ": Reading \"" << filename << "\"" << std::endl;

	// open hdf5 file
	hid_t file_id = H5Fopen( filename.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT );
	if (file_id < 0)
	{
		std::cerr << __func__ << ": Error, failed to open file, abort..." << std::endl;
		return false;
	}

	double ver = 1.0;
	if (HDF5AttributeSize(file_id, "/", "Version")==1)
		H5LTget_attribute_double(file_id, "/", "Version", &ver);

	if (ver<2.0)
	{
		std::cerr << __func__ << ": Error, older file versions are no longer supported, abort..." << std::endl;
		H5Fclose(file_id);
		return false;
	}

	int db_size = -1;
	if (HDF5AttributeSize(file_id, "/DiscData", "DB_Size")==1)
		H5LTget_attribute_int(file_id, "/DiscData", "DB_Size", &db_size);
	if (db_size<0)
	{
		std::cerr << __func__ << ": Error, can't read database size, abort..." << std::endl;
		H5Fclose(file_id);
		return false;
	}

	// the tables of the database must have one value per material
	for (const char* table : {"epsR", "kappa", "mueR", "sigma", "density"})
	{
		hssize_t qty = HDF5AttributeSize(file_id, "/DiscData", table);
		if ((qty>=0) && (qty!=db_size))
		{
			std::cerr << __func__ << ": Error, \"" << table << "\" has " << qty << " values, DB_Size is " << db_size << ", abort..." << std::endl;
			H5Fclose(file_id);
			return false;
		}
	}

	m_DB_size = db_size;
	if (H5Lexists(file_id, "/DiscData", H5P_DEFAULT)<=0)
	{
		std::cerr << __func__ << ": Error, can't read database, abort..." << std::endl;
		H5Fclose(file_id);
		return false;
	}

	hid_t dataset = H5Dopen2(file_id, "/DiscData", H5P_DEFAULT);
	if (dataset<0)
	{
		std::cerr << __func__ << ": Error, can't open database" << std::endl;
		H5Fclose(file_id);
		return 0;
	}

	// read database
	delete[] m_Disc_epsR;
	if (H5LTfind_attribute(dataset, "epsR")==1)
	{
		m_Disc_epsR = new float[db_size];
		H5LTget_attribute_float(file_id, "/DiscData", "epsR", m_Disc_epsR);
	}
	else
	{
		std::cerr << __func__ << ": No \"/DiscData/epsR\" found, skipping..." << std::endl;
		m_Disc_epsR=NULL;
	}

	delete[] m_Disc_kappa;
	if (H5LTfind_attribute(dataset, "kappa")==1)
	{
		m_Disc_kappa = new float[db_size];
		H5LTget_attribute_float(file_id, "/DiscData", "kappa", m_Disc_kappa);
	}
	else
	{
		std::cerr << __func__ << ": No \"/DiscData/kappa\" found, skipping..." << std::endl;
		m_Disc_kappa=NULL;
	}

	delete[] m_Disc_mueR;
	if (H5LTfind_attribute(dataset, "mueR")==1)
	{
		m_Disc_mueR = new float[db_size];
		H5LTget_attribute_float(file_id, "/DiscData", "mueR", m_Disc_mueR);
	}
	else
	{
		std::cerr << __func__ << ": No \"/DiscData/mueR\" found, skipping..." << std::endl;
		m_Disc_mueR=NULL;
	}

	delete[] m_Disc_sigma;
	if (H5LTfind_attribute(dataset, "sigma")==1)
	{
		m_Disc_sigma = new float[db_size];
		H5LTget_attribute_float(file_id, "/DiscData", "sigma", m_Disc_sigma);
	}
	else
	{
		std::cerr << __func__ << ": No \"/DiscData/sigma\" found, skipping..." << std::endl;
		m_Disc_sigma=NULL;
	}

	delete[] m_Disc_Density;
	if (H5LTfind_attribute(dataset, "density")==1)
	{
		m_Disc_Density = new float[db_size];
		H5LTget_attribute_float(file_id, "/DiscData", "density", m_Disc_Density);
	}
	else
	{
		std::cerr << __func__ << ": no \"/DiscData/density\" found, skipping..." << std::endl;
		m_Disc_Density=NULL;
	}

	H5Dclose(dataset);
	H5Fclose(file_id);

	// read mesh
	size_t size;
	int rank;
	size_t numCells = 1;
	size_t numNodes = 1;
	std::string names[] = {"/mesh/x","/mesh/y","/mesh/z"};
	// without voxel data m_Size and m_mesh are not used, also if reading fails below
	delete[] m_Disc_Ind;
	m_Disc_Ind = NULL;
	for (int n=0; n<3; ++n)
	{
		m_mesh[n] = (float*)ReadDataSet(filename, names[n], H5T_NATIVE_FLOAT, rank, size);
		if ((m_mesh[n]==NULL) || (rank!=1) || (size<=1))
		{
			std::cerr << __func__ << ": Error, failed to read or invalid mesh, abort..." << std::endl;
			return false;
		}
		// one direction fits into m_Size, all nodes can still be counted
		if ((size > UINT_MAX) || (numNodes > SIZE_MAX/size))
		{
			std::cerr << __func__ << ": Error, the mesh is too large, abort..." << std::endl;
			return false;
		}
		numNodes*=size;
		m_Size[n]=static_cast<unsigned int>(size);
		numCells*=(m_Size[n]-1);
	}

	m_Disc_Ind = (uint8*)ReadDataSet(filename, "/DiscData", H5T_NATIVE_UINT8, rank, size, true);

	if ((m_Disc_Ind==NULL) || (rank!=3) || (size!=numCells))
	{
		std::cerr << __func__ << ": Error, can't read database indizies or size/rank is invalid, abort..." << std::endl;
		delete[] m_Disc_Ind;
		m_Disc_Ind = NULL;
		return false;
	}
	return true;
}

void CSPropDiscMaterial::ShowPropertyStatus(std::ostream& stream)
{
	CSProperties::ShowPropertyStatus(stream);
	stream << " --- Discrete Material Properties --- " << std::endl;
	stream << "  Data-Base Size:\t: " << m_DB_size << std::endl;
	stream << "  Number of Voxels:\t: " << m_Size[0] << "x" << m_Size[1] << "x" << m_Size[2] << std::endl;
	stream << " Background Material Properties: " << std::endl;
	stream << "  Isotropy\t: " << bIsotropy << std::endl;
	stream << "  Epsilon_R\t: " << Epsilon[0].GetValueString() << ", "  << Epsilon[1].GetValueString() << ", "  << Epsilon[2].GetValueString()  << std::endl;
	stream << "  Kappa\t\t: " << Kappa[0].GetValueString() << ", "  << Kappa[1].GetValueString() << ", "  << Kappa[2].GetValueString()  << std::endl;
	stream << "  Mue_R\t\t: " << Mue[0].GetValueString() << ", "  << Mue[1].GetValueString() << ", "  << Mue[2].GetValueString()  << std::endl;
	stream << "  Sigma\t\t: " << Sigma[0].GetValueString() << ", "  << Sigma[1].GetValueString() << ", "  << Sigma[2].GetValueString()  << std::endl;
	stream << "  Density\t: " << Density.GetValueString() << std::endl;
}

bool CSPropDiscMaterial::GetPolyDataModel(std::vector<double>& points, std::vector<unsigned int>& quads, bool transform)
{
	points.clear();
	quads.clear();

	// the voxel data is loaded lazily, make sure it is available before using it
	EnsureFileLoaded();

	// without valid data the unsigned loop bounds below would underflow (m_Size-1)
	// and m_Disc_Ind/m_mesh would be dereferenced as NULL
	if ((m_Disc_Ind==NULL) || (m_mesh[0]==NULL) || (m_mesh[1]==NULL) || (m_mesh[2]==NULL)
		|| (m_Size[0]<2) || (m_Size[1]<2) || (m_Size[2]<2))
	{
		std::cerr << __func__ << ": Error, no valid discrete material data available, skipping model creation..." << std::endl;
		return false;
	}

	// point index of each node in the current (0) and next (1) xy-plane, UINT_MAX if not created yet
	std::vector<unsigned int> pointIdx[2];
	pointIdx[0].assign(size_t(m_Size[0])*m_Size[1],UINT_MAX);
	pointIdx[1].assign(size_t(m_Size[0])*m_Size[1],UINT_MAX);

	size_t mat_idx, mat_idx_down;
	unsigned int mat_up_val, mat_down_val;
	bool bd, bu;
	int nP, nPP;
	unsigned int pos[3],rpos[3];

	// append the point index of node rpos (rpos[2] relative to the plane pos[2]), creating the point if necessary
	auto addPoint = [&]()
	{
		size_t mesh_idx = rpos[0] + size_t(rpos[1])*m_Size[0];
		unsigned int& idx = pointIdx[rpos[2]][mesh_idx];
		if (idx==UINT_MAX)
		{
			idx = static_cast<unsigned int>(points.size()/3);
			points.push_back(m_mesh[0][rpos[0]]);
			points.push_back(m_mesh[1][rpos[1]]);
			points.push_back(m_mesh[2][pos[2]+rpos[2]]);
		}
		quads.push_back(idx);
	};

	// sweep over mesh nodes (not cells): a surface may also sit on the very last
	// node of the data set, i.e. when the material reaches the boundary
	for (pos[2]=0;pos[2]<m_Size[2];++pos[2])
	{ // each xy-plane
		pointIdx[0].swap(pointIdx[1]);
		std::fill(pointIdx[1].begin(),pointIdx[1].end(),UINT_MAX);
		for (pos[0]=0;pos[0]<m_Size[0];++pos[0])
			for (pos[1]=0;pos[1]<m_Size[1];++pos[1])
			{
				for (int n=0;n<3;++n)
				{
					// the quad spans one cell in both perpendicular directions
					if ((pos[(n+1)%3]>=m_Size[(n+1)%3]-1) || (pos[(n+2)%3]>=m_Size[(n+2)%3]-1))
						continue;

					// reset relative pos
					rpos[0]=pos[0];
					rpos[1]=pos[1];
					rpos[2]=pos[2];
					bd = false;
					bu = false;

					// material of the cells above/below the face at node pos[n];
					// everything outside the data set is background
					mat_up_val = 0;
					mat_down_val = 0;
					if (pos[n]<m_Size[n]-1)
					{
						mat_idx = VoxelIndex(pos, m_Size);
						mat_up_val = m_Disc_Ind[mat_idx];
					}
					if (pos[n]>0)
					{
						rpos[n] = pos[n]-1; // set relative pos
						mat_idx_down  = VoxelIndex(rpos, m_Size);
						rpos[n] = pos[n]; // reset relative pos
						mat_down_val = m_Disc_Ind[mat_idx_down];
					}

					if ((mat_up_val>0) && (mat_down_val==0))
						bd=true;
					else if ((mat_up_val==0) && (mat_down_val>0))
						bu=true;
					if (!bu && !bd)
						continue;

					rpos[0]=pos[0];
					rpos[1]=pos[1];
					rpos[2]=0;
					nP = (n+1)%3;
					nPP = (n+2)%3;
					// the four corners in turn
					if (bu) // surface up
					{
						addPoint();
						++rpos[nP];  addPoint();
						++rpos[nPP]; addPoint();
						--rpos[nP];  addPoint();
					}
					else // surface down
					{
						addPoint();
						++rpos[nPP]; addPoint();
						++rpos[nP];  addPoint();
						--rpos[nPP]; addPoint();
					}
				}
			}
	}

	// with more points than the indices can number, those have wrapped around
	if (points.size()/3 > UINT_MAX)
	{
		std::cerr << __func__ << ": Error, too many points for the surface model" << std::endl;
		points.clear();
		quads.clear();
		return false;
	}

	if (!transform)
		return true;

	// model coordinates are mesh coordinates: scale first, then transform
	for (size_t n=0;n<points.size();n+=3)
	{
		double* p = &points[n];
		for (int i=0;i<3;++i)
			p[i]*=m_Scale;
		if (m_Transform)
			m_Transform->Transform(p,p);
	}
	return true;
}
