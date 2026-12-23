function CSX = AddMetal(CSX, name, varargin)
%function CSX = AddMetal(CSX, name, varargin)
%
% Add a metal property (PEC) to CSX with the given name.
% For a conductor with finite conductivity see AddConductingSheet, or
% AddMaterial with 'Kappa'.
% Remember to add at least one or more geometrical primitives to any
% property.
%
% optional arguments:
% - 'Seamless': 1: the surface has no gaps when it is meshed, what is
%               connected stays connected; a sheet stays open at its rim, a
%               solid is closed. 0: gaps are accepted. Not given: up to the
%               solver.
%
% example:
%
%     CSX = AddMetal(CSX,'metal'); %create PEC with propName 'metal'
%     CSX = AddBox(CSX,'metal',10,[0 0 0],[100 100 200]); %assign box
%
%     CSX = AddMetal(CSX,'horn','Seamless',1); %a surface without gaps
%
% See also AddConductingSheet, AddMaterial, AddExcitation, AddProbe, AddDump, AddBox
% 
% CSXCAD matlab interface
% -----------------------
% author: Thorsten Liebig

% check if this property already exists
[type_found pos] = FindProperty(CSX, name);

% without optional arguments, accept already existing metal with this name
if ((pos>0) && strcmp(type_found,'Metal') && isempty(varargin))
    return
end

CSX = AddProperty(CSX, 'Metal', name, varargin{:});
