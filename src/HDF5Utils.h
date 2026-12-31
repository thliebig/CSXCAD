/*
*	Copyright (C) 2026 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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

// internal header, not installed

#pragma once

#include <hdf5.h>

//! Number of values of an attribute, -1 if there is none.
/*!
  H5LTget_attribute_*() reads all of them, so check this against the room there
  is for them before.
  */
inline hssize_t HDF5AttributeSize(hid_t file_id, const char* obj_name, const char* attr_name)
{
	if (H5Aexists_by_name(file_id, obj_name, attr_name, H5P_DEFAULT) <= 0)
		return -1;
	hid_t attr = H5Aopen_by_name(file_id, obj_name, attr_name, H5P_DEFAULT, H5P_DEFAULT);
	if (attr < 0)
		return -1;
	hid_t space = H5Aget_space(attr);
	hssize_t qty = H5Sget_simple_extent_npoints(space);
	H5Sclose(space);
	H5Aclose(attr);
	return qty;
}
