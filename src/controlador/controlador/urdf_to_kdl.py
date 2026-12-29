import PyKDL

from urdf_parser_py.urdf import URDF
from kdl_parser_py.urdf import treeFromUrdfModel


def create_kdl_chain(robot_description, base_link, tip_link):

    # Interpretar o XML do URDF
    robot = URDF.from_xml_string(robot_description)

    # Converter URDF para KDL Tree
    result = treeFromUrdfModel(robot)

    # Algumas versões retornam (success, tree)
    if isinstance(result, tuple):
        success, tree = result

        if not success:
            raise RuntimeError("Falha ao criar KDL Tree")
    else:
        tree = result

    # Extrair a cadeia cinemática
    chain = tree.getChain(base_link, tip_link)

    if chain.getNrOfSegments() == 0:
        raise RuntimeError(
            f"Nenhuma cadeia encontrada entre {base_link} e {tip_link}"
        )

    # Identificar as juntas móveis na ordem da KDL Chain
    joint_names = []

    for i in range(chain.getNrOfSegments()):

        segment = chain.getSegment(i)
        joint = segment.getJoint()

        if joint.getType() != PyKDL.Joint.Fixed:
            joint_names.append(joint.getName())

    return tree, chain, joint_names