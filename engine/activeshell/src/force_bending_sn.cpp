#include "force_bending_sn.hpp"

namespace AS 
{
void ForceBendingSN::compute() 
{ 
    for (auto& he : _system.mesh().mHalfEdges) 
    {
        if (!he.inUse) continue; // skip unused half-edges

        auto& v0 = _system.mesh().mVertices[he.to]; // vertex this half-edge points to
        auto& v2 = _system.mesh().mVertices[he.from];   // vertex this half-edge points from

        if (he.pair == invalid_index) continue; // WebShell: nothing bends at the boundary
        if (v0.id > v2.id) continue; // skip pairs (we only process one direction)

        double kappa = _params.at(he._property.he_type_name).kappa; // spring constant

        auto& hep = _system.mesh().mHalfEdges[he.pair]; // opposite half-edge
        const auto& face_1 = _system.mesh().mFaces[he.face]; // get the face this half-edge belongs to
        const auto& face_2 = _system.mesh().mFaces[hep.face]; // get the face for the opposite half-edge

        Vec3 n1 = face_1.n; // normal vector of face 1
        Vec3 n2 = face_2.n; // normal vector of face 2

        auto& he_next = _system.mesh().mHalfEdges[he.next]; // next half-edge in the loop
        auto& hep_next = _system.mesh().mHalfEdges[hep.next]; // next half-edge in the opposite loop

        auto& v1 = _system.mesh().mVertices[he_next.to]; // vertex at the end of the next half-edge
        auto& v3 = _system.mesh().mVertices[hep_next.to]; // vertex at the end of the next half-edge in the opposite loop

        const Mat3x3 tr_grad_r0_n1 = T(_system.mesh().grad_face_norm(face_1.id, v0.id)); // gradient of face 1 normal w.r.t. v0
        const Mat3x3 tr_grad_r0_n2 = T(_system.mesh().grad_face_norm(face_2.id, v0.id)); // gradient of face 2 normal w.r.t. v0
        const Mat3x3 tr_grad_r2_n1 = T(_system.mesh().grad_face_norm(face_1.id, v2.id)); // gradient of face 2 normal w.r.t. v2
        const Mat3x3 tr_grad_r2_n2 = T(_system.mesh().grad_face_norm(face_2.id, v2.id)); // gradient of face 2 normal w.r.t. v2
        const Mat3x3 tr_grad_r1_n1 = T(_system.mesh().grad_face_norm(face_1.id, he_next.to)); // gradient of next vertex normal w.r.t. v1
        const Mat3x3 tr_grad_r3_n2 = T(_system.mesh().grad_face_norm(face_2.id, hep_next.to)); // gradient of next vertex normal w.r.t. v3

        const Vec3 F0 = kappa*(tr_grad_r0_n1*n2 + tr_grad_r0_n2*n1);
        const Vec3 F2 = kappa*(tr_grad_r2_n1*n2 + tr_grad_r2_n2*n1);
        const Vec3 F1 = kappa*(tr_grad_r1_n1*n2);
        const Vec3 F3 = kappa*(tr_grad_r3_n2*n1);

        v0._property.force += F0;
        v2._property.force += F2;

        v1._property.force += F1;
        v3._property.force += F3;
        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(v0.id, this->name(), F0);
        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(v2.id, this->name(), F2);
        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(v1.id, this->name(), F1);
        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(v3.id, this->name(), F3);
    }
}

double ForceBendingSN::energy() const 
{
    double total_energy = 0.0;
    for (const auto& he : _system.mesh().mHalfEdges) 
    {
        if (!he.inUse) continue; // skip unused half-edges

        const auto& v0 = _system.mesh().mVertices[he.to]; // vertex this half-edge points to
        const auto& v2 = _system.mesh().mVertices[he.from];   // vertex this half-edge points from

        if (he.pair == invalid_index) continue; // WebShell: nothing bends at the boundary
        if (v0.id > v2.id) continue; // skip pairs (we only process one direction)

        double kappa = _params.at(he._property.he_type_name).kappa; // spring constant

        const auto& hep = _system.mesh().mHalfEdges[he.pair]; // opposite half-edge
        const auto& face_1 = _system.mesh().mFaces[he.face]; // get the face this half-edge belongs to
        const auto& face_2 = _system.mesh().mFaces[hep.face]; // get the face for the opposite half-edge

        Vec3 n1 = face_1.n; // normal vector of face 1
        Vec3 n2 = face_2.n; // normal vector of face 2

        double eng = kappa*(1.0 - n1.dot(n2));;
        _system.add_vertex_energy_component(v0.id, this->name(), 0.5 * eng);
        _system.add_vertex_energy_component(v2.id, this->name(), 0.5 * eng);

        total_energy += eng; // bending energy contribution
       
    }
    return total_energy;
}

}