function CSX = AddConductingSheet(CSX, name, conductivity, thickness, varargin)
%function CSX = AddConductingSheet(CSX, name, conductivity, thickness, varargin)
%
% Add a conductor with finite conductivity, e.g. copper, to CSX with the
% given name. For a perfect conductor see AddMetal; AddMaterial with 'Kappa'
% describes a conductor with finite conductivity too, as a lossy medium.
% Remember to add at least one or more geometrical primitives to any
% property. The thickness is that of 2D primitives, which have none of their
% own. A solver may use it for bodies thinner than the mesh, too.
%
% optional arguments:
% - 'Roughness':    surface roughness, the rms height of the surface
%                   profile (Rq), in m; 0 (default) is a smooth surface.
%                   For a Gaussian profile Rq = sqrt(pi/2)*Ra, about 1.25*Ra;
%                   Rz has no fixed relation to Rq. How the roughness is
%                   modelled, if at all, is up to the solver.
% - 'Seamless':     1: the surface has no gaps when it is meshed, 0: gaps
%                   are accepted, not given: up to the solver, see AddMetal
%
% Hint:
%   Set the conductivity to 0 to fall back to a perfect metal (AddMetal)
%
% example:
%
%     % create the conducting material peroperty, e.g. 40um thick copper
%     CSX = AddConductingSheet(CSX,'copper',56e6,40e-6);
%     % assign box the 2D box --> 40um thick sheet
%     CSX = AddBox(CSX,'copper',10,[0 -50 200],[1000 50 200]);
%
%     % the same copper with a surface roughness of 1um rms
%     CSX = AddConductingSheet(CSX,'rough_copper',56e6,40e-6,'Roughness',1e-6);
%
% See also AddMaterial, AddMetal, AddExcitation, AddBox
%
% CSXCAD matlab interface
% -----------------------
% author: Thorsten Liebig 2012


% fall back to ideal pec for a zero conductivity
if (conductivity==0)
    args = {};
    for n=1:2:numel(varargin)
        if strcmp(varargin{n},'Seamless')
            args = varargin(n:n+1);
        end
    end
    CSX = AddMetal(CSX,name,args{:});
    return;
end

if ((conductivity<0) || (thickness<0))
    error('CSXCAD:AddConductingSheet','a negative conductivity or thickness is invalid');
end

CSX = AddProperty(CSX, 'ConductingSheet', name,'Conductivity',conductivity,'Thickness',thickness,varargin{:});
