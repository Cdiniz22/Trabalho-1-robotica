#define _USE_MATH_DEFINES
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <Eigen/Dense>
#include <rclcpp/rclcpp.hpp>
#include <geometry_msgs/msg/pose_stamped.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <std_msgs/msg/string.hpp>
#include <kdl/chainfksolverpos_recursive.hpp>
#include <kdl/chainjnttojacsolver.hpp>
#include <kdl_parser/kdl_parser.hpp>
#include <urdf/model.h>

class Controller : public rclcpp::Node
{
public:
    Controller() : Node("controller")
    {
        K_           = declare_parameter("K", 5.0);              // ganho [1/s]
        feedforward_ = declare_parameter("feedforward", true);   // true: lei (b), false: lei (a)
        controladas_ = declare_parameter("controlled_joints", std::vector<std::string>{
            "joint_1", "joint_2", "joint_3", "joint_4", "joint_5", "joint_6"});
        chute_ = declare_parameter("seed", std::vector<double>{0.0, -M_PI_2, M_PI_2, 0.0, M_PI_2, 0.0});
        if (chute_.size() != controladas_.size())
            throw std::runtime_error("'seed' e 'controlled_joints' precisam ter o mesmo tamanho.");

        carregaModelo();
        calculaTheta0();

        jointPub_ = create_publisher<sensor_msgs::msg::JointState>("joint_states", 10);
        erroPub_  = create_publisher<geometry_msgs::msg::TwistStamped>("tracking_error", 10);

        inicio_ = now();
        using geometry_msgs::msg::PoseStamped;
        using geometry_msgs::msg::TwistStamped;
        poseSub_ = create_subscription<PoseStamped>("tcp_pose", 10,
            [this](const PoseStamped::SharedPtr m) {
                // descarta poses calculadas antes de este nó mandar no robô
                if (rclcpp::Time(m->header.stamp) >= inicio_) pose_ = m;
            });
        desPoseSub_ = create_subscription<PoseStamped>("desired_pose", 10,
            [this](const PoseStamped::SharedPtr m) { poseDes_ = m; });
        desTwistSub_ = create_subscription<TwistStamped>("desired_twist", 10,
            [this](const TwistStamped::SharedPtr m) { twistDes_ = m; });

        timer_ = create_wall_timer(std::chrono::milliseconds(10), [this]() { timerCB(); });
        RCLCPP_INFO(get_logger(), "Pronto. Lei (%s), K = %.2f", feedforward_ ? "b" : "a", K_);
    }

private:
    // ---------- preparação (uma vez) ----------
    void carregaModelo()
    {
        std::string urdfTexto;
        auto sub = create_subscription<std_msgs::msg::String>(
            "robot_description", rclcpp::QoS(1).transient_local(),
            [&urdfTexto](const std_msgs::msg::String::SharedPtr m) { urdfTexto = m->data; });
        while (rclcpp::ok() && urdfTexto.empty())
        {
            RCLCPP_WARN_SKIPFIRST_THROTTLE(get_logger(), *get_clock(), 1000,
                                           "Esperando /robot_description...");
            rclcpp::spin_some(get_node_base_interface());
            rclcpp::sleep_for(std::chrono::milliseconds(10));
        }

        KDL::Tree tree;
        if (!kdl_parser::treeFromString(urdfTexto, tree))
            throw std::runtime_error("Falha ao montar a arvore KDL.");
        if (!tree.getChain("deposition_frame", "torch_tcp", chain_))
            throw std::runtime_error("Falha ao obter a cadeia deposition_frame -> torch_tcp.");
        if (!modelo_.initString(urdfTexto))
            throw std::runtime_error("Falha ao ler os limites do URDF.");

        fk_  = std::make_unique<KDL::ChainFkSolverPos_recursive>(chain_);
        jac_ = std::make_unique<KDL::ChainJntToJacSolver>(chain_);

        // nomes das juntas na ordem da cadeia: [dkp_2, dkp_1, joint_1, ..., joint_6]
        for (unsigned int k = 0; k < chain_.getNrOfSegments(); k++)
        {
            const KDL::Joint &j = chain_.getSegment(k).getJoint();
            if (j.getType() != KDL::Joint::Fixed) nomes_.push_back(j.getName());
        }

        // em que coluna do Jacobiano está cada junta controlada
        for (const auto &nome : controladas_)
        {
            auto it = std::find(nomes_.begin(), nomes_.end(), nome);
            if (it == nomes_.end()) throw std::runtime_error("Junta fora da cadeia: " + nome);
            colunas_.push_back(static_cast<int>(it - nomes_.begin()));
        }

        theta_.resize(chain_.getNrOfJoints());
        KDL::SetToZero(theta_);                       // a mesa fica em zero
    }

    // Jacobiano só das juntas controladas (6x6 enquanto a mesa está parada)
    Eigen::MatrixXd jacobiano(const KDL::JntArray &q)
    {
        KDL::Jacobian J(chain_.getNrOfJoints());      // 6x8, escrito em deposition_frame
        jac_->JntToJac(q, J);
        Eigen::MatrixXd Jc(6, colunas_.size());
        for (size_t i = 0; i < colunas_.size(); i++) Jc.col(i) = J.data.col(colunas_[i]);
        return Jc;
    }

    static Eigen::VectorXd vetor(const KDL::Twist &t)
    {
        Eigen::VectorXd v(6);
        v << t.vel.x(), t.vel.y(), t.vel.z(), t.rot.x(), t.rot.y(), t.rot.z();
        return v;
    }

    // u = J† v
    static Eigen::VectorXd pinv(const Eigen::MatrixXd &J, const Eigen::VectorXd &v)
    {
        return J.completeOrthogonalDecomposition().solve(v);
    }

    // cinemática inversa numérica (Newton), usada só para achar theta0
    bool resolveIK(const KDL::Frame &alvo, KDL::JntArray &q)
    {
        for (int it = 0; it < 300; it++)
        {
            KDL::Frame x;
            fk_->JntToCart(q, x);
            const Eigen::VectorXd e = vetor(KDL::diff(x, alvo));
            if (e.norm() < 1e-8) return dentroDosLimites(q);
            Eigen::VectorXd dq = pinv(jacobiano(q), e);
            const double maior = dq.cwiseAbs().maxCoeff();
            if (maior > 0.2) dq *= 0.2 / maior;       // passo curto (fora da malha de controle)
            for (size_t i = 0; i < colunas_.size(); i++) q(colunas_[i]) += dq(i);
        }
        return false;
    }

    bool dentroDosLimites(KDL::JntArray &q)
    {
        for (int c : colunas_)
        {
            q(c) = std::remainder(q(c), 2.0 * M_PI);  // para [-pi, pi]
            const auto j = modelo_.getJoint(nomes_[c]);
            if (j && j->type == urdf::Joint::REVOLUTE && j->limits &&
                (q(c) < j->limits->lower || q(c) > j->limits->upper)) return false;
        }
        return true;
    }

    void calculaTheta0()
    {
        const KDL::Frame wp1(KDL::Rotation::RPY(M_PI, 0.0, M_PI_2), KDL::Vector(0.04, 0.0, 0.0));
        std::mt19937 gen(1);
        std::uniform_real_distribution<double> sorteio(-M_PI, M_PI);

        for (int tentativa = 0; tentativa < 500; tentativa++)
        {
            KDL::JntArray q = theta_;
            for (size_t i = 0; i < colunas_.size(); i++)
                q(colunas_[i]) = (tentativa == 0) ? chute_[i] : sorteio(gen);
            if (!resolveIK(wp1, q)) continue;

            theta_ = q;
            RCLCPP_INFO(get_logger(), "theta0 (waypoint 1), tentativa %d:", tentativa + 1);
            for (int c : colunas_)
                RCLCPP_INFO(get_logger(), "  %s = %8.4f rad (%7.2f graus)",
                            nomes_[c].c_str(), theta_(c), theta_(c) * 180.0 / M_PI);
            const double smin = jacobiano(theta_).jacobiSvd().singularValues().minCoeff();
            RCLCPP_INFO(get_logger(), "  menor valor singular de J: %.4f", smin);
            return;
        }
        throw std::runtime_error("Nao achei theta0 para o waypoint 1 dentro dos limites.");
    }

    // ---------- malha de controle (100 Hz) ----------
    static KDL::Frame paraFrame(const geometry_msgs::msg::Pose &p)
    {
        return KDL::Frame(
            KDL::Rotation::Quaternion(p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w),
            KDL::Vector(p.position.x, p.position.y, p.position.z));
    }

    bool recente(const std_msgs::msg::Header &h) const
    {
        return (now() - rclcpp::Time(h.stamp)).seconds() < 0.2;
    }

    void timerCB()
    {
        const double dt = 0.01;
        Eigen::VectorXd u = Eigen::VectorXd::Zero(colunas_.size());

        // sem dados novos dos outros nós, u = 0 e o robô fica parado
        if (pose_ && poseDes_ && twistDes_ &&
            recente(pose_->header) && recente(poseDes_->header) && recente(twistDes_->header))
        {
            const KDL::Frame x  = paraFrame(pose_->pose);
            const KDL::Frame xd = paraFrame(poseDes_->pose);

            const KDL::Twist erro = KDL::diff(x, xd);     // e = xd - x (posição e orientação)
            Eigen::VectorXd ubar = K_ * vetor(erro);
            if (feedforward_)
            {
                const auto &t = twistDes_->twist;
                Eigen::VectorXd xdPonto(6);
                xdPonto << t.linear.x, t.linear.y, t.linear.z, t.angular.x, t.angular.y, t.angular.z;
                ubar += xdPonto;
            }
            u = pinv(jacobiano(theta_), ubar);            // u = J† [xd_ponto + K e]

            const double maior = u.cwiseAbs().maxCoeff();
            if (maior > 0.1)                              // só avisa: saturar é proibido no T1
                RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 500,
                                     "|u| = %.3f rad/s passou de 0.1", maior);

            geometry_msgs::msg::TwistStamped m;
            m.header.stamp = now();
            m.header.frame_id = "deposition_frame";
            m.twist.linear.x = erro.vel.x();  m.twist.angular.x = erro.rot.x();
            m.twist.linear.y = erro.vel.y();  m.twist.angular.y = erro.rot.y();
            m.twist.linear.z = erro.vel.z();  m.twist.angular.z = erro.rot.z();
            erroPub_->publish(m);
        }

        sensor_msgs::msg::JointState js;
        js.header.stamp = now();
        js.name = nomes_;
        js.velocity.assign(nomes_.size(), 0.0);
        for (size_t i = 0; i < colunas_.size(); i++)
        {
            theta_(colunas_[i]) += u(i) * dt;             // faz o papel do robô
            js.velocity[colunas_[i]] = u(i);
        }
        for (size_t i = 0; i < nomes_.size(); i++) js.position.push_back(theta_(i));
        jointPub_->publish(js);
    }

    double K_;
    bool feedforward_;
    std::vector<std::string> controladas_, nomes_;
    std::vector<double> chute_;
    std::vector<int> colunas_;

    KDL::Chain chain_;
    urdf::Model modelo_;
    std::unique_ptr<KDL::ChainFkSolverPos_recursive> fk_;
    std::unique_ptr<KDL::ChainJntToJacSolver> jac_;
    KDL::JntArray theta_;

    rclcpp::Time inicio_;
    geometry_msgs::msg::PoseStamped::SharedPtr pose_, poseDes_;
    geometry_msgs::msg::TwistStamped::SharedPtr twistDes_;
    rclcpp::Subscription<geometry_msgs::msg::PoseStamped>::SharedPtr poseSub_, desPoseSub_;
    rclcpp::Subscription<geometry_msgs::msg::TwistStamped>::SharedPtr desTwistSub_;
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr jointPub_;
    rclcpp::Publisher<geometry_msgs::msg::TwistStamped>::SharedPtr erroPub_;
    rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char *argv[])
{
    rclcpp::init(argc, argv);
    try
    {
        rclcpp::spin(std::make_shared<Controller>());
    }
    catch (const std::exception &e)
    {
        RCLCPP_FATAL(rclcpp::get_logger("controller"), "%s", e.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}